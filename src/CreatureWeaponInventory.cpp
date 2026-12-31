#include "pch.h"
#include "CreatureWeaponInventory.h"
#include "CreatureWeaponInventoryRules.h"
#include "GameIDs.h"
#include "Catalog.h"

#include "fusionframework/Hooks.h"
#undef ERROR

namespace b21lotw::weapons::inventory
{
    namespace
    {
        struct ControllerPrefix
        {
            std::byte prefix[0x68];
            RE::ActorHandle attacker;
            std::byte body[0x178 - 0x6C];
            RE::Actor* cachedAttacker;
        };
        static_assert(offsetof(ControllerPrefix, attacker) == 0x68);
        static_assert(offsetof(ControllerPrefix, cachedAttacker) == 0x178);

        struct ItemPrefix
        {
            std::byte base[0x10];
            RE::BGSObjectInstance item;
        };
        static_assert(offsetof(ItemPrefix, item) == 0x10);

        struct EquipmentPrefix
        {
            RE::BSTArray<ItemPrefix*> items;
            std::byte scores[0x18];
        };
        static_assert(sizeof(EquipmentPrefix) == 0x30);

        struct EquippedItem
        {
            ItemPrefix* item;
            std::uint64_t time;
        };

        struct InventoryPrefix
        {
            ControllerPrefix* controller;
            RE::BSTArray<ItemPrefix*> candidates[7];
            RE::BSTArray<RE::BGSObjectInstance> primary;
            RE::BSTArray<RE::TESForm*> secondary;
            void* equipSlots;
            std::byte itemDataMap[0x30];
            RE::BSTArray<RE::BGSObjectInstance> defaults;
            EquipmentPrefix desired;
            EquipmentPrefix current;
            RE::BSTArray<EquippedItem> equipped;
            std::byte timersAndRanges[0x44];
            RE::BSReadWriteLock lock;
        };
        static_assert(offsetof(InventoryPrefix, primary) == 0xB0);
        static_assert(offsetof(InventoryPrefix, secondary) == 0xC8);
        static_assert(offsetof(InventoryPrefix, defaults) == 0x118);
        static_assert(offsetof(InventoryPrefix, desired) == 0x130);
        static_assert(offsetof(InventoryPrefix, current) == 0x160);
        static_assert(offsetof(InventoryPrefix, equipped) == 0x190);
        static_assert(offsetof(InventoryPrefix, lock) == 0x1EC);

        using AddItemFn = bool (*)(InventoryPrefix*, const RE::BGSObjectInstance*);
        using UpdateFn = void (*)(InventoryPrefix*);
        AddItemFn originalAddItem{};
        UpdateFn originalUpdate{};
        std::unordered_map<const RE::TESRace*, std::vector<std::uint32_t>> races;

        RE::NiPointer<RE::Actor> Owner(const InventoryPrefix* inventory)
        {
            if (!inventory || !inventory->controller) {
                return {};
            }
            auto* controller = inventory->controller;
            return controller->cachedAttacker ? RE::NiPointer<RE::Actor>(controller->cachedAttacker) : controller->attacker.get();
        }

        bool AddItem(InventoryPrefix* inventory, const RE::BGSObjectInstance* item)
        {
            if (item && item->object && item->object->GetFormType() == RE::ENUM_FORM_ID::kWEAP) {
                const auto actor = Owner(inventory);
                if (actor) {
                    const auto found = races.find(actor->race);
                    if (found != races.end() && !AllowsCandidate(true, true, found->second, item->object->GetFormID(),
                        actor->race->unarmedWeapon ? actor->race->unarmedWeapon->GetFormID() : 0)) {
                        return false;
                    }
                }
            }
            return originalAddItem(inventory, item);
        }

        bool HasRejectedCandidate(const InventoryPrefix* inventory, const RE::TESRace* race,
            std::span<const std::uint32_t> admitted)
        {
            const auto unarmed = race->unarmedWeapon ? race->unarmedWeapon->GetFormID() : 0;
            const auto rejected = [&](const RE::BGSObjectInstance& item) {
                return item.object && !AllowsCandidate(true, item.object->GetFormType() == RE::ENUM_FORM_ID::kWEAP,
                    admitted, item.object->GetFormID(), unarmed);
            };
            const auto rejectedItem = [&](const ItemPrefix* item) { return item && rejected(item->item); };
            for (const auto& candidates : inventory->candidates) {
                if (std::any_of(candidates.begin(), candidates.end(), rejectedItem)) {
                    return true;
                }
            }
            return std::any_of(inventory->primary.begin(), inventory->primary.end(), rejected) ||
                std::any_of(inventory->defaults.begin(), inventory->defaults.end(), rejected) ||
                std::any_of(inventory->desired.items.begin(), inventory->desired.items.end(), rejectedItem) ||
                std::any_of(inventory->current.items.begin(), inventory->current.items.end(), rejectedItem) ||
                std::any_of(inventory->equipped.begin(), inventory->equipped.end(),
                    [&](const EquippedItem& item) { return rejectedItem(item.item); });
        }

        void Update(InventoryPrefix* inventory)
        {
            const auto actor = Owner(inventory);
            if (actor) {
                const auto found = races.find(actor->race);
                if (found != races.end()) {
                    const RE::BSAutoWriteLock guard(inventory->lock);
                    if (HasRejectedCandidate(inventory, actor->race, found->second)) {
                        // LoadGame bypasses admission; Init omits these auxiliary pools.
                        inventory->primary.clear();
                        inventory->secondary.clear();
                        inventory->defaults.clear();
                        static REL::Relocation<UpdateFn> initialize{ ids::CombatInventoryInitialize };
                        initialize(inventory);
                    }
                }
            }
            originalUpdate(inventory);
        }

    }

    bool Install(const std::vector<Actor>& actors)
    {
        static bool installed{};
        if (installed || actors.empty()) {
            return true;
        }
        try {
            decltype(races) prepared;
            for (const auto& actor : actors) {
                auto* race = catalog::Require<RE::TESRace>(actor.race, "creature inventory race");
                std::vector<std::uint32_t> admitted;
                for (const auto& attack : actor.attacks) {
                    for (const auto& weapon : attack.weapons) {
                        admitted.push_back(catalog::Require<RE::TESObjectWEAP>(weapon, "creature inventory weapon")->GetFormID());
                    }
                }
                std::sort(admitted.begin(), admitted.end());
                admitted.erase(std::unique(admitted.begin(), admitted.end()), admitted.end());
                if (const auto found = prepared.find(race); found != prepared.end() && found->second != admitted) {
                    throw std::runtime_error("Conflicting creature inventory profiles for " + actor.race);
                }
                prepared.emplace(race, std::move(admitted));
            }
            races = std::move(prepared);
            const fusionframework::hooks::Hook hooks[]{
                { ids::CombatInventoryAddObject, reinterpret_cast<void*>(AddItem), reinterpret_cast<void**>(&originalAddItem) },
                { ids::CombatInventoryUpdate, reinterpret_cast<void*>(Update), reinterpret_cast<void**>(&originalUpdate) }
            };
            if (!fusionframework::hooks::Install(hooks, "Creature combat inventory")) {
                throw std::runtime_error("Cannot install creature combat inventory hooks");
            }
            installed = true;
            REX::INFO("Converted creature combat inventory eligibility registered for {} races", races.size());
            return true;
        } catch (const std::exception& error) {
            races.clear();
            REX::ERROR("Cannot register converted creature combat inventory: {}", error.what());
            return false;
        }
    }
}