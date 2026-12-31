#include "pch.h"
#include "FnvRadiation.h"
#include "FnvRadiationHud.h"
#include "FnvRadiationRules.h"
#include "GameIDs.h"
#include "fusionframework/ActorUpdate.h"
#include "Catalog.h"

#include "fusionframework/Explosions.h"
#undef ERROR
#undef min
#undef max
#include <atomic>
#include <mutex>
#include <optional>
#include <unordered_set>
#include <nlohmann/json.hpp>

namespace b21lotw::fnv_radiation
{
    namespace
    {
        bool hooked{};
        std::atomic<bool> radiationOn{};  // set once the catalogs and HUD are in
        std::unordered_map<const RE::TESBoundObject*, Cloud> profiles;
        std::unordered_set<const RE::TESRace*> creatureRaces;
        std::optional<Settings> settings;
        RE::ActorValueInfo* rads{};
        RE::ActorValueInfo* resistance{};
        std::unordered_set<const RE::TESWaterForm*> irradiatedWaters;
        const RE::Setting* feetThreshold{};
        std::atomic<float> playerExposure{};

        float PlayerExposure() { return playerExposure.load(std::memory_order_relaxed); }

        struct Instance
        {
            RE::ObjectRefHandle owner;
            Cloud cloud;
            float age{};
        };

        struct ActorTimer
        {
            RE::ObjectRefHandle owner;
            float elapsed{};
        };

        std::mutex stateMutex;
        std::unordered_map<std::uint32_t, Instance> instances;
        std::unordered_map<std::uint32_t, ActorTimer> timers;

        static_assert(offsetof(RE::Explosion, age) == 0x528);
        static_assert(offsetof(RE::Explosion, obj3Dlifetime) == 0x52C);

        void CheckInit(RE::Explosion* explosion, bool initialized)
        {
            if (!initialized || !explosion || !radiationOn.load(std::memory_order_acquire)) {
                return;
            }
            const auto found = profiles.find(explosion->GetObjectReference());
            if (found == profiles.end()) {
                return;
            }
            // FNV keeps the reference alive until both visual and radiation lifetimes expire.
            explosion->obj3Dlifetime = std::max(explosion->obj3Dlifetime, found->second.dissipation);
            auto handle = explosion->GetHandle();
            std::scoped_lock lock(stateMutex);
            if (explosion->age < found->second.dissipation && !explosion->IsDeleted()) {
                instances.insert_or_assign(handle.get_handle(), Instance{ handle, found->second, explosion->age });
            } else {
                instances.erase(handle.get_handle());
            }
        }

        // Rads per second from water too shallow for the game to cast its contact spell, such as Megaton's pool.
        float ShallowWaterRads(RE::Actor& player)
        {
            auto* cell = player.parentCell;
            if (irradiatedWaters.empty() || !cell) { return 0; }
            using DepthFn = float (*)(const RE::Actor*, const RE::NiPoint3&, RE::TESObjectCELL*, RE::ObjectRefHandle*);
            static REL::Relocation<DepthFn> depth{ ids::IsPointDeepUnderWater };
            RE::ObjectRefHandle placed;
            if (!OnlySourceWades(depth(&player, player.data.location, cell, &placed), feetThreshold->GetFloat())) { return 0; }
            const RE::TESWaterForm* water = player.loadedData ? player.loadedData->currentWaterType : nullptr;
            if (const auto reference = water ? nullptr : placed.get()) { water = reference->GetObjectReference()->GetWaterType(); }
            if (!water) { water = cell->GetWaterType(); }
            if (!irradiatedWaters.contains(water)) { return 0; }
            float rate{};
            for (auto* effect : water->contactSpell->listOfEffects) {
                const auto* setting = effect ? effect->effectSetting : nullptr;
                const auto passes = [&](const RE::TESCondition& conditions) { return !conditions || conditions(&player, &player); };
                if (setting && setting->data.primaryAV == rads && passes(effect->conditions) && passes(setting->conditions)) {
                    rate += effect->data.magnitude * player.CheckResistance(water->contactSpell, effect, nullptr);
                }
            }
            return rate;
        }

        void UpdateActor(RE::Actor* actor, float seconds)
        {
            if (!actor || !std::isfinite(seconds) || seconds <= 0) {
                return;
            }
            const bool player = actor->GetIsPlayerOwner();
            if (actor->IsDead(true)) {
                if (player) { playerExposure.store(0, std::memory_order_relaxed); }
                return;
            }
            if (!player && !creatureRaces.contains(actor->race)) {
                return;
            }
            auto handle = actor->GetHandle();
            float elapsed{};
            std::vector<Instance> active;
            {
                std::scoped_lock lock(stateMutex);
                std::erase_if(timers, [](const auto& pair) { return !pair.second.owner.get(); });
                auto& timer = timers[handle.get_handle()];
                timer.owner = handle;
                elapsed = timer.elapsed = AdvanceTimer(timer.elapsed, seconds, *settings);
                std::erase_if(instances, [](const auto& pair) {
                    const auto reference = pair.second.owner.get();
                    return !reference || reference->IsDeleted();
                });
                for (const auto& [key, instance] : instances) {
                    active.push_back(instance);
                }
            }
            if (!player && elapsed <= settings->reevaluationRate) {
                return;
            }
            float strongest{};
            const float resist = actor->GetActorValue(*resistance);
            for (const auto& instance : active) {
                const auto reference = instance.owner.get();
                if (!reference || reference->IsDeleted()) {
                    continue;
                }
                const float distance = actor->GetDistanceFromReference(reference.get(), false, true);
                strongest = std::max(strongest, Exposure(instance.cloud, instance.age, distance, resist, player, *settings));
            }
            float delta{};
            if (player) {
                const float wading = ShallowWaterRads(*actor);
                playerExposure.store(strongest + wading, std::memory_order_relaxed);
                delta = wading * seconds;
            }
            if (AcceptExposure(strongest, elapsed, player, *settings)) {
                {
                    std::scoped_lock lock(stateMutex);
                    timers[handle.get_handle()].elapsed = 0;
                }
                delta += RadiationDelta(strongest, elapsed, actor->GetActorValue(*rads), *settings);
            }
            if (delta > 0) {
                using SendFn = void (*)(const RE::NiPointer<RE::TESObjectREFR>&, bool);
                static REL::Relocation<SendFn> send{ ids::SendRadiationDamage };
                const RE::NiPointer<RE::TESObjectREFR> target(actor);
                send(target, false);
            }
            if (delta != 0 && (!player || !RE::PlayerCharacter::GetSingleton()->IsGodMode())) {
                actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *rads, delta);
            }
        }

        float Number(const nlohmann::json& object, const char* key)
        {
            const float value = object.at(key).get<float>();
            if (!std::isfinite(value) || value < 0) {
                throw std::runtime_error(std::string("Invalid FNV radiation value ") + key);
            }
            return value;
        }

        void LoadCatalog(const nlohmann::json& catalog)
        {
            if (catalog.at("version").get<int>() != 1) {
                throw std::runtime_error("Unsupported FNV radiation catalog version");
            }
            const auto& data = catalog.at("settings");
            const Settings source{
                Number(data, "accumulation_rate"), Number(data, "decay_rate"),
                Number(data, "reevaluation_rate"), Number(data, "player_max_resistance"),
                Number(data, "avoid_threshold")
            };
            // FNV settings are global GMSTs, so every converted plugin must agree on them.
            if (source.playerMaxResistance > 100 || (settings && *settings != source)) {
                throw std::runtime_error("Conflicting FNV radiation source settings");
            }
            std::unordered_map<const RE::TESBoundObject*, Cloud> staged;
            for (const auto& entry : catalog.at("explosions")) {
                const auto* explosion = catalog::Require<RE::BGSExplosion>(entry.at("explosion"), "radiation explosion");
                const Cloud cloud{ Number(entry, "level"), Number(entry, "dissipation"), Number(entry, "radius_bs") };
                if (cloud.level <= 0 || cloud.dissipation <= 0 || cloud.radius <= 0 || profiles.contains(explosion) ||
                    !staged.emplace(explosion, cloud).second) {
                    throw std::runtime_error("Invalid or duplicate FNV radiation explosion");
                }
            }
            std::vector<const RE::TESRace*> races;
            for (const auto& value : catalog.at("creature_races")) {
                races.push_back(catalog::Require<RE::TESRace>(value, "radiation creature race"));
            }
            settings = source;
            profiles.merge(staged);
            creatureRaces.insert(races.begin(), races.end());
        }

        void ClearCatalog()
        {
            profiles.clear();
            creatureRaces.clear();
            settings.reset();
        }
    }

    void Reset()
    {
        {
            std::scoped_lock lock(stateMutex);
            instances.clear();
            timers.clear();
            playerExposure.store(0, std::memory_order_relaxed);
        }
        hud::Reset();
    }

    bool Install()
    {
        static bool installed{};
        if (installed) {
            return true;
        }
        try {
            for (const auto& document : catalog::Load("FnvRadiation")) {
                try {
                    LoadCatalog(document.json);
                } catch (const std::exception& error) {
                    REX::ERROR("FnvRadiation/{}: {}; catalog skipped", document.owner, error.what());
                }
            }
            if (profiles.empty()) {
                ClearCatalog();
                return true;
            }
            rads = RE::TESForm::GetFormByID<RE::ActorValueInfo>(0x2E1);
            resistance = RE::TESForm::GetFormByID<RE::ActorValueInfo>(0x2EA);
            if (!rads || !resistance) {
                throw std::runtime_error("Native radiation actor values are unavailable");
            }
        } catch (const std::exception& error) {
            ClearCatalog();
            REX::ERROR("Cannot load FNV radiation catalogs: {}", error.what());
            return false;
        }
        feetThreshold = RE::GameSettingCollection::GetSingleton()->GetSetting("fFeetUnderwaterThreshold");
        for (const auto* water : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESWaterForm>()) {
            const auto* file = water && water->contactSpell ? water->GetFile(0) : nullptr;
            if (feetThreshold && file && (_stricmp(file->filename, "FNV.esm") == 0 || _stricmp(file->filename, "FO3.esm") == 0)) {
                irradiatedWaters.insert(water);
            }
        }
        // After fusion-papyrus' explosion camera shake (100). A listener cannot be removed: it checks `radiationOn`.
        if (!hooked && !(hooked = fusionframework::explosions::AfterInit3D(200, &CheckInit))) {
            ClearCatalog();
            return false;
        }
        if (!hud::Install(PlayerExposure)) {
            ClearCatalog();
            return false;
        }
        fusionframework::actors::OnUpdate(UpdateActor);
        installed = true;
        radiationOn.store(true, std::memory_order_release);
        REX::INFO("FNV radiation active: {} explosions, {} creature races, {} waters", profiles.size(), creatureRaces.size(), irradiatedWaters.size());
        return true;
    }
}