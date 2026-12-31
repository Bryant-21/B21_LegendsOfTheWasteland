#include "pch.h"
#include "PerkFeatures.h"
#include "GameIDs.h"
#include "SkillRules.h"
#include "Skills.h"

#include "fusionframework/FormLookup.h"
#include "fusionframework/Hooks.h"
#include "fusionframework/PlayerUpdate.h"

#include <unordered_set>

namespace b21lotw::perk_features
{
    namespace
    {
        constexpr std::string_view kPlugin = "FNV.esm";

        RE::BGSPerk* quickDraw{};
        RE::BGSPerk* meltdown{};
        RE::BGSPerk* spotter{};
        RE::BGSPerk* searchAndMark{};
        std::array<RE::BGSPerk*, 2> enhancedSensors{};
        RE::BGSExplosion* meltdownExplosion{};
        RE::TESEffectShader* spotterShader{};
        RE::TESEffectShader* searchAndMarkShader{};

        bool Owns(RE::Actor& player, RE::BGSPerk* perk) { return perk && player.GetPerkRank(perk) != 0; }

        // ---- Quick Draw ----

        using UpdateAnimationFn = void (*)(RE::PlayerCharacter*, float);
        UpdateAnimationFn originalUpdateAnimation{};

        // FO4's graphs have no equip-speed variable, so the whole graph runs faster while the weapon moves.
        void UpdateAnimation(RE::PlayerCharacter* player, float delta)
        {
            constexpr float kQuickDrawSpeed = 1.5F;
            const auto state = player->weaponState;
            const bool moving = state != RE::WEAPON_STATE::kSheathed && state != RE::WEAPON_STATE::kDrawn;
            originalUpdateAnimation(player, moving && Owns(*player, quickDraw) ? delta * kQuickDrawSpeed : delta);
        }

        // ---- Meltdown ----

        struct SpawnExplosionData
        {
            RE::BGSExplosion* explosion{};
            RE::TESObjectCELL* cell{};
            RE::TESObjectREFR* owner{};
            RE::TESObjectREFR* exploded{};
            RE::TESObjectREFR* spawner{};
            void* spell{};
            void* effect{};
            void* caster{};
            RE::NiPoint3 origin;
            alignas(16) RE::NiMatrix3 rotation;
            float scale{ 1.0F };
        };
        static_assert(offsetof(SpawnExplosionData, origin) == 0x40);
        static_assert(offsetof(SpawnExplosionData, rotation) == 0x50);
        static_assert(offsetof(SpawnExplosionData, scale) == 0x80);

        bool HoldsEnergyWeapon(const RE::Actor& actor)
        {
            auto* process = actor.currentProcess ? actor.currentProcess->middleHigh : nullptr;
            if (!process) return false;
            const RE::BSAutoLock guard{ process->equippedItemsLock };
            return std::ranges::any_of(process->equippedItems, [](const RE::EquippedItem& item) {
                return item.equipIndex.index == 0 && skills::WeaponSkill(item.item.object) == skills::kEnergyWeapons;
            });
        }

        // The player owns the blast, so its own kills melt down too: FNV's perk warns of the chain reaction.
        void Melt(RE::TESObjectREFR& victim, RE::PlayerCharacter& player)
        {
            auto* cell = victim.GetParentCell();
            if (!cell || !victim.Get3D()) return;
            SpawnExplosionData data;
            data.explosion = meltdownExplosion;
            data.cell = cell;
            data.owner = &player;
            data.spawner = &victim;
            data.origin = victim.Get3D()->worldBound.center;
            data.rotation.MakeIdentity();
            static REL::Relocation<RE::Explosion* (*)(SpawnExplosionData&)> spawn{ ids::SpawnExplosion };
            spawn(data);
        }

        struct DeathSink final : RE::BSTEventSink<RE::TESDeathEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent& event, RE::BSTEventSource<RE::TESDeathEvent>*) override
            {
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (!event.dead || !event.actorDying || !player || event.actorKiller.get() != player) return RE::BSEventNotifyControl::kContinue;
                if (!Owns(*player, meltdown) || !HoldsEnergyWeapon(*player)) return RE::BSEventNotifyControl::kContinue;
                // A frame later: the blast hits actors, and this runs inside a kill.
                if (const auto* tasks = F4SE::GetTaskInterface()) tasks->AddTask([victim = event.actorDying] {
                    if (auto* killer = RE::PlayerCharacter::GetSingleton()) Melt(*victim, *killer);
                });
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // ---- Spotter, Search and Mark ----

        bool Aiming(const RE::Actor& actor)
        {
            return actor.gunState == RE::GUN_STATE::kSighted || actor.gunState == RE::GUN_STATE::kFireSighted;
        }

        void AddHostiles(RE::Actor& player, std::unordered_set<RE::TESObjectREFR*>& marked)
        {
            for (const auto& handle : RE::ProcessLists::GetSingleton()->highActorHandles) {
                const auto actor = handle.get();
                if (actor && actor->Get3D() && !actor->IsDead(false) && actor->GetHostileToActor(&player)) marked.insert(actor.get());
            }
        }

        bool Searched(const RE::TESBoundObject& base)
        {
            constexpr std::uint32_t kFood = 1U << 1;
            if (const auto* chem = base.As<RE::AlchemyItem>()) return (chem->data.flags & kFood) == 0;
            if (const auto* weapon = base.As<RE::TESObjectWEAP>()) return weapon->weaponData.type == RE::WEAPON_TYPE::kGun;
            return base.Is(RE::ENUM_FORM_ID::kAMMO);
        }

        void AddItems(RE::Actor& player, std::unordered_set<RE::TESObjectREFR*>& marked)
        {
            constexpr float kShortDistance = 1500.0F;
            RE::TES::GetSingleton()->ForEachReferenceInRange(&player, kShortDistance, [&](RE::TESObjectREFR* ref) {
                const auto* base = ref ? ref->GetObjectReference() : nullptr;
                if (base && ref->Get3D() && Searched(*base)) marked.insert(ref);
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        // Ours are found by their shader, so highlights a save brought back end here too.
        void Highlight(RE::TESEffectShader* shader, std::unordered_set<RE::TESObjectREFR*> marked)
        {
            constexpr float kUntilFinished = 3600.0F;
            RE::ProcessLists::GetSingleton()->ForEachShaderEffect([&](RE::ShaderReferenceEffect* effect) {
                if (effect->effectData == shader && !effect->finished && marked.erase(effect->target.get().get()) == 0) effect->finished = true;
                return RE::BSContainer::ForEachResult::kContinue;
            });
            for (auto* ref : marked) ref->ApplyEffectShader(shader, kUntilFinished);
        }

        void UpdateHighlights(RE::PlayerCharacter* player, float delta)
        {
            constexpr float kInterval = 0.25F;
            static float elapsed{};
            if ((elapsed += delta) < kInterval) return;
            elapsed = 0.0F;
            if (!RE::ProcessLists::GetSingleton() || !RE::TES::GetSingleton()) return;
            const bool aiming = Aiming(*player);
            std::unordered_set<RE::TESObjectREFR*> hostiles, items;
            if (aiming && Owns(*player, spotter)) AddHostiles(*player, hostiles);
            if (aiming && Owns(*player, searchAndMark)) AddItems(*player, items);
            if (spotterShader) Highlight(spotterShader, std::move(hostiles));
            if (searchAndMarkShader) Highlight(searchAndMarkShader, std::move(items));
        }

        // ---- Enhanced Sensors ----

        using FindHudActorsFn = void (*)(RE::PlayerCharacter*);
        FindHudActorsFn originalFindHudActors{};

        // The engine puts an enemy on the compass once it fights the player, within a Perception-based distance. ED-E adds
        // every hostile actor, cloaked or not yet aware, out to twice that.
        void FindHudActors(RE::PlayerCharacter* player)
        {
            constexpr float kSensorRange = 2.0F;
            constexpr std::uint32_t kUnconscious = 3;
            originalFindHudActors(player);
            if (!std::ranges::any_of(enhancedSensors, [&](auto* perk) { return Owns(*player, perk); })) return;
            static REL::Relocation<float (*)()> compassDistance{ ids::HostileCompassDistance };
            const float range = compassDistance() * kSensorRange;
            const RE::BSAutoLock guard{ player->actorToDisplayOnHUDLock };
            auto& shown = player->actorsToDisplayOnTheHUD;
            for (const auto& handle : RE::ProcessLists::GetSingleton()->highActorHandles) {
                const auto actor = handle.get();
                if (!actor || !actor->Get3D() || actor->IsDead(false) || actor->lifeState == kUnconscious) continue;
                if (actor->GetPosition().GetSquaredDistance(player->GetPosition()) > range * range || !actor->GetHostileToActor(player)) continue;
                if (std::ranges::find(shown, handle) == shown.end()) shown.push_back(handle);
            }
        }

        template <class T>
        void Find(T*& form, std::uint32_t id)
        {
            form = fusionframework::forms::LookupForm<T>(id, kPlugin);
            if (!form) REX::WARN("perk features: {:06X} missing from {}", id, kPlugin);
        }
    }

    bool Install()
    {
        if (!fusionframework::forms::LoadedFile(kPlugin)) return true;
        Find(quickDraw, 0x1377FE);
        Find(meltdown, 0x14609A);
        Find(spotter, 0x15C60C);
        Find(searchAndMark, 0x15C611);
        Find(enhancedSensors[0], 0x15C60E);
        Find(enhancedSensors[1], 0x80DF65);
        Find(meltdownExplosion, 0x07078C);
        Find(spotterShader, 0x15FF60);
        Find(searchAndMarkShader, 0x15FF61);

        fusionframework::player::OnUpdate(100, &UpdateHighlights);
        static DeathSink deaths;
        if (auto* source = RE::TESDeathEvent::GetEventSource(); source && meltdownExplosion) source->RegisterSink(&deaths);
        const bool drawing = fusionframework::hooks::Install({ ids::PlayerUpdateAnimation, reinterpret_cast<void*>(&UpdateAnimation),
            reinterpret_cast<void**>(&originalUpdateAnimation) }, "Quick Draw");
        const bool sensors = fusionframework::hooks::Install({ ids::FindActorsToDisplayOnTheHUD, reinterpret_cast<void*>(&FindHudActors),
            reinterpret_cast<void**>(&originalFindHudActors) }, "Enhanced Sensors");
        return drawing && sensors;
    }
}
