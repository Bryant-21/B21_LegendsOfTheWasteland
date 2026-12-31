#include "pch.h"
#include "CreatureWeapons.h"
#include "CreatureWeaponRules.h"
#include "CreatureWeaponInventory.h"
#include "CreatureMovement.h"
#include "GameIDs.h"
#include "fusionframework/ActorUpdate.h"
#include "Catalog.h"

#include <RE/B/BGSAttackData.h>
#include "fusionframework/Hooks.h"
#undef ERROR

namespace b21lotw::weapons
{
    namespace
    {
        struct RuntimeAttack
        {
            AttackKind kind;
            std::uint32_t equipIndex;
            std::vector<std::uint32_t> weapons;
            std::optional<GraphGate> graphGate;
            std::optional<std::int32_t> aimBank;

            bool operator==(const RuntimeAttack&) const = default;
        };

        using Attacks = std::unordered_map<std::string, RuntimeAttack>;
        std::unordered_map<const RE::TESRace*, Attacks> races;
        using ChanceFn = float (*)(RE::Actor*, RE::Actor*, RE::BGSAttackData*);
        ChanceFn originalChance{};

        void UpdateAimBank(RE::Actor* actor, const Attacks& attacks)
        {
            static const RE::BSFixedString variable("B21SourceWeaponBank");
            std::int32_t previous{};
            if (!actor->GetGraphVariableImplInt(variable, previous)) { return; }
            using GetItemFn = RE::BGSObjectInstance* (*)(RE::Actor*, RE::BGSObjectInstance*, std::uint32_t);
            static REL::Relocation<GetItemFn> getItem{ RE::ID::Actor::GetEquippedItem };
            std::unordered_map<std::uint32_t, std::uint32_t> slots;
            std::vector<EquippedAimBank> equipped;
            const auto unarmed = actor->race->unarmedWeapon ? actor->race->unarmedWeapon->GetFormID() : 0;
            for (const auto& [event, attack] : attacks) {
                auto found = slots.find(attack.equipIndex);
                if (found == slots.end()) {
                    RE::BGSObjectInstance item{ nullptr, nullptr };
                    getItem(actor, &item, attack.equipIndex);
                    found = slots.emplace(attack.equipIndex, item.object ? item.object->GetFormID() : 0).first;
                }
                const auto weapon = found->second;
                const bool natural = attack.kind == AttackKind::Natural;
                if (natural ? weapon == 0 || weapon == unarmed : std::find(attack.weapons.begin(), attack.weapons.end(), weapon) != attack.weapons.end()) {
                    equipped.push_back({ attack.equipIndex, natural ? unarmed : weapon, attack.aimBank.value_or(0), natural });
                }
            }
            std::optional<std::uint32_t> owner;
            if (actor->combatController) {
                // The current-priority controller owns Actor::SetLookAtTarget, including multi-slot combat.
                const auto* aim = *reinterpret_cast<const std::byte* const*>(reinterpret_cast<const std::byte*>(actor->combatController) + 0xB8);
                if (aim) { owner = *reinterpret_cast<const std::uint32_t*>(aim + 0x30); }
            }
            actor->SetGraphVariableInt(variable, SelectAimBank(equipped, owner, previous, actor->GetWeaponMagicDrawn()));
        }

        void UpdateAim(RE::Actor* actor, float)
        {
            if (!actor || !races.contains(actor->race)) {
                return;
            }
            UpdateAimBank(actor, races.at(actor->race));
            static const RE::BSFixedString variable("B21SourceWeaponPitch");
            float previous{};
            if (!actor->GetGraphVariableImplFloat(variable, previous)) {
                return;
            }
            using LookingFn = float (*)(const RE::Actor*);
            using TargetFn = bool (*)(const RE::Actor*, RE::NiPoint3&);
            static REL::Relocation<LookingFn> getLooking{ ids::ActorGetLooking };
            static REL::Relocation<TargetFn> getTarget{ ids::ActorGetLookAtTarget };
            // GetAimLooking reads graph output; use the AI input to avoid feeding the blend back into itself.
            float pitch = getLooking(actor);
            RE::NiPoint3 target;
            if (getTarget(actor, target)) {
                const auto origin = actor->GetPosition();
                pitch = PitchToTarget(target.x - origin.x, target.y - origin.y, target.z - origin.z, pitch);
            }
            if (std::isfinite(pitch)) {
                actor->SetGraphVariableFloat(variable, pitch);
            }
        }

        float AttackChance(RE::Actor* actor, RE::Actor* target, RE::BGSAttackData* attack)
        {
            if (actor && attack) {
                const auto race = races.find(actor->race);
                if (race != races.end()) {
                    const auto found = race->second.find(attack->event.c_str());
                    if (found != race->second.end()) {
                        const auto& rule = found->second;
                        if (rule.kind == AttackKind::Ranged) {
                            return 0.0F;
                        }
                        std::optional<std::int32_t> gateValue;
                        if (rule.graphGate) {
                            std::int32_t value{};
                            if (actor->GetGraphVariableImplInt(RE::BSFixedString(rule.graphGate->name.c_str()), value)) {
                                gateValue = value;
                            }
                        }
                        if (!AllowsGraphGate(rule.graphGate, gateValue)) {
                            return 0.0F;
                        }
                        // BGSEquipIndex is passed in r8d; its CommonLib destructor changes the C++ ABI.
                        using GetItemFn = RE::BGSObjectInstance* (*)(RE::Actor*, RE::BGSObjectInstance*, std::uint32_t);
                        static REL::Relocation<GetItemFn> getItem{ RE::ID::Actor::GetEquippedItem };
                        RE::BGSObjectInstance item{ nullptr, nullptr };
                        getItem(actor, &item, rule.equipIndex);
                        const auto equipped = item.object ? item.object->GetFormID() : 0;
                        const auto unarmed = actor->race->unarmedWeapon ? actor->race->unarmedWeapon->GetFormID() : 0;
                        if (!AllowsEquipment(rule.kind, rule.weapons, equipped, unarmed)) {
                            return 0.0F;
                        }
                    }
                }
            }
            return originalChance(actor, target, attack);
        }

    }

    bool Install()
    {
        static bool installed{};
        if (installed) {
            return true;
        }
        try {
            std::unordered_map<const RE::TESRace*, Attacks> prepared;
            std::vector<Actor> inventoryActors;
            std::unordered_map<const RE::TESRace*, movement::Profile> movementRaces;
            for (const auto& document : catalog::Load("", ".creature-weapons.json")) {
                // Staged per catalog so one stale or conflicting catalog cannot disable the others.
                auto stagedAttacks = prepared;
                auto stagedInventory = inventoryActors;
                auto stagedMovement = movementRaces;
                try {
                    for (const auto& actor : ReadCatalog(document.json)) {
                        stagedInventory.push_back(actor);
                        catalog::Require<RE::TESNPC>(actor.npc, "creature weapon NPC");
                        auto* race = catalog::Require<RE::TESRace>(actor.race, "creature weapon race");
                        if (!actor.movement.empty()) {
                            movement::Profile profile{ actor.movement, {} };
                            for (const auto& attack : actor.attacks) {
                                if (attack.graphGate && attack.graphGate->movementOpening) {
                                    profile.openingGates.push_back(attack.graphGate->name);
                                }
                            }
                            std::sort(profile.openingGates.begin(), profile.openingGates.end());
                            profile.openingGates.erase(std::unique(profile.openingGates.begin(), profile.openingGates.end()), profile.openingGates.end());
                            const auto found = stagedMovement.find(race);
                            if (found != stagedMovement.end() && found->second != profile) {
                                throw std::runtime_error("Conflicting creature movement profiles for race " + actor.race);
                            }
                            stagedMovement.emplace(race, std::move(profile));
                        }
                        Attacks attacks;
                        for (const auto& source : actor.attacks) {
                            if (source.equipIndex >= race->equipSlotArray.size()) {
                                throw std::runtime_error("Creature attack equip index is outside its race slots");
                            }
                            RuntimeAttack attack{ source.kind, source.equipIndex, {}, source.graphGate, source.aimBank };
                            for (const auto& weapon : source.weapons) {
                                attack.weapons.push_back(catalog::Require<RE::TESObjectWEAP>(weapon, "creature attack weapon")->GetFormID());
                            }
                            std::sort(attack.weapons.begin(), attack.weapons.end());
                            attacks.emplace(source.event, std::move(attack));
                        }
                        const auto found = stagedAttacks.find(race);
                        if (found != stagedAttacks.end() && found->second != attacks) {
                            throw std::runtime_error("Conflicting creature weapon profiles for race " + actor.race);
                        }
                        stagedAttacks.emplace(race, std::move(attacks));
                    }
                    prepared = std::move(stagedAttacks);
                    inventoryActors = std::move(stagedInventory);
                    movementRaces = std::move(stagedMovement);
                } catch (const std::exception& error) {
                    REX::ERROR("{}.creature-weapons.json: {}; catalog skipped", document.owner, error.what());
                }
            }
            if (prepared.empty()) {
                return true;
            }
            if (!inventory::Install(inventoryActors)) {
                throw std::runtime_error("Cannot register creature inventory eligibility");
            }
            races = std::move(prepared);
            if (!fusionframework::hooks::Install({ ids::CalcAttackChance, reinterpret_cast<void*>(AttackChance),
                    reinterpret_cast<void**>(&originalChance) }, "Creature weapon selection")) {
                races.clear();
                throw std::runtime_error("Cannot install creature weapon selection hook");
            }
            fusionframework::actors::OnUpdate(UpdateAim);
            movement::Register(std::move(movementRaces));
            installed = true;
            REX::INFO("Converted creature weapon selection registered for {} races", races.size());
            return true;
        } catch (const std::exception& error) {
            REX::ERROR("Cannot register converted creature weapons: {}", error.what());
            return false;
        }
    }
}