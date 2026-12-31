#include "pch.h"
#include "FnvRadiationHud.h"
#include "FnvRadiationRules.h"
#include "GameIDs.h"

#include "fusionframework/Hooks.h"
#undef ERROR
#undef min
#undef max
#include <mutex>

namespace b21lotw::fnv_radiation::hud
{
    namespace
    {
        using DisplaySource = RE::BSTValueEventSource<RE::CurrentRadsDisplayMagnitude>;
        using CountSource = RE::BSTValueEventSource<RE::CurrentRadiationSourceCount>;

        struct ModelPrefix
        {
            std::byte prefix[176];
            DisplaySource display;
            RE::BSTValueEventSource<RE::CurrentRadsPercentOfLethal> percent;
            CountSource count;
            std::byte arrays[280];
            std::uint32_t ingestionCount;
            std::byte timers[88];
            RE::BSSpinLock arrayLock;
        };
        static_assert(sizeof(DisplaySource) == 24);
        static_assert(offsetof(ModelPrefix, display) == 176);
        static_assert(offsetof(ModelPrefix, count) == 224);
        static_assert(offsetof(ModelPrefix, ingestionCount) == 528);
        static_assert(offsetof(ModelPrefix, arrayLock) == 620);

        using UpdateFn = void (*)(ModelPrefix*);
        UpdateFn originalUpdate{};
        UpdateFn originalSound{};
        float (*readExposure)(){};
        thread_local ModelPrefix* deferredSound{};
        std::recursive_mutex stateMutex;
        ModelPrefix* previousModel{};
        RE::BSTOptional<float> nativeDisplay;
        RE::BSTOptional<std::uint32_t> nativeCount;
        bool overlayApplied{};

        template <class Event>
        auto Read(RE::BSTValueEventSource<Event>& source)
        {
            RE::BSAutoLock lock(source.dataLock);
            return source.optionalValue;
        }

        template <class Event>
        void Write(RE::BSTValueEventSource<Event>& source, const RE::BSTOptional<typename Event::value_type>& value)
        {
            RE::BSAutoLock lock(source.dataLock);
            source.optionalValue = value;
        }

        void Sound(ModelPrefix* model)
        {
            if (model != deferredSound) {
                originalSound(model);
            }
        }

        void Update(ModelPrefix* model)
        {
            std::scoped_lock lock(stateMutex);
            float exposure = readExposure();
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* pipboy = RE::PipboyManager::GetSingleton();
            if (!player || player->IsDead(true) || (pipboy && pipboy->QPipboyActive() && !RE::PowerArmor::ActorInPowerArmor(*player))) {
                exposure = 0;
            }
            const bool hadOverlay = overlayApplied && previousModel == model;
            if (!hadOverlay && exposure <= 0) {
                originalUpdate(model);
                return;
            }
            if (hadOverlay) {
                Write(model->display, nativeDisplay);
                Write(model->count, nativeCount);
            }
            // Let the native model calculate its own sources before adding the converted cloud.
            const auto previousDeferred = deferredSound;
            deferredSound = model;
            originalUpdate(model);
            deferredSound = previousDeferred;
            nativeDisplay = Read(model->display);
            nativeCount = Read(model->count);
            if (exposure > 0) {
                bool ingestion{};
                {
                    RE::BSAutoLock arrayLock(model->arrayLock);
                    ingestion = model->ingestionCount > 0;
                }
                const float display = HudMagnitude(nativeDisplay.value_or(0), exposure, ingestion || nativeCount.value_or(0) > 0);
                Write(model->display, RE::BSTOptional<float>(display));
                Write(model->count, RE::BSTOptional<std::uint32_t>(nativeCount.value_or(0) + 1));
            }
            using DisplayBroadcast = void (*)(DisplaySource*);
            using CountBroadcast = void (*)(CountSource*);
            static REL::Relocation<DisplayBroadcast> displayBroadcast{ ids::BroadcastRadiationMagnitude };
            static REL::Relocation<CountBroadcast> countBroadcast{ ids::BroadcastRadiationSourceCount };
            displayBroadcast(&model->display);
            countBroadcast(&model->count);
            originalSound(model);
            previousModel = model;
            overlayApplied = exposure > 0;
        }
    }

    void Reset()
    {
        std::scoped_lock lock(stateMutex);
        previousModel = nullptr;
        overlayApplied = false;
        nativeDisplay.reset();
        nativeCount.reset();
    }

    bool Install(float (*exposure)())
    {
        readExposure = exposure;
        const fusionframework::hooks::Hook hooks[]{
            { ids::UpdateRadiationHUD, reinterpret_cast<void*>(&Update), reinterpret_cast<void**>(&originalUpdate) },
            { ids::UpdateRadiationSound, reinterpret_cast<void*>(&Sound), reinterpret_cast<void**>(&originalSound) }
        };
        return fusionframework::hooks::Install(hooks, "FNV radiation HUD");
    }
}