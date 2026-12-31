#include "pch.h"
#include "ActorUpdates.h"
#include "FnvActorStats.h"
#include "GameIDs.h"

#include "fusionframework/ActorUpdate.h"
#include "fusionframework/Hooks.h"
#undef ERROR
#undef min
#undef max

namespace b21lotw::actor_updates
{
    namespace
    {
        using BaseValueFn = float (*)(const RE::ActorValueOwner*, const RE::ActorValueInfo&);
        BaseValueFn originalCurrentValue{};
        BaseValueFn originalPermanentValue{};
        float NativeBaseValue(const RE::ActorValueOwner* owner, const RE::ActorValueInfo& value)
        {
            return fusionframework::actors::NativeBaseValue(*const_cast<RE::Actor*>(static_cast<const RE::Actor*>(owner)), value);
        }

        bool GetBaseValue(RE::Actor& actor, const RE::ActorValueInfo& value, float& result)
        {
            const auto legacy = fnv_stats::GetBaseValue(&actor, static_cast<const RE::ActorValueOwner*>(&actor), value, &NativeBaseValue);
            if (legacy) result = *legacy;
            return legacy.has_value();
        }

        float GetCurrentValue(const RE::ActorValueOwner* owner, const RE::ActorValueInfo& value)
        {
            fnv_stats::InvalidateCachedValue(const_cast<RE::Actor*>(static_cast<const RE::Actor*>(owner)), value);
            return originalCurrentValue(owner, value);
        }

        float GetPermanentValue(const RE::ActorValueOwner* owner, const RE::ActorValueInfo& value)
        {
            fnv_stats::InvalidateCachedValue(const_cast<RE::Actor*>(static_cast<const RE::Actor*>(owner)), value);
            return originalPermanentValue(owner, value);
        }
    }

    bool Install()
    {
        static bool installed{};
        if (installed) {
            return true;
        }
        // Ahead of Northern Fables' level-scaled stats (200).
        if (fnv_stats::HasActors()) fusionframework::actors::AddBaseValueOverride(100, &GetBaseValue);
        if (!fusionframework::actors::Install()) {
            return false;
        }
        std::vector<fusionframework::hooks::Hook> hooks;
        if (fnv_stats::HasActors()) {
            hooks.insert(hooks.end(), {
                { ids::GetCurrentActorValue, reinterpret_cast<void*>(&GetCurrentValue), reinterpret_cast<void**>(&originalCurrentValue) },
                { ids::GetPermanentActorValue, reinterpret_cast<void*>(&GetPermanentValue), reinterpret_cast<void**>(&originalPermanentValue) }
            });
        }
        if (!hooks.empty() && !fusionframework::hooks::Install(hooks, "Legacy actor stats")) {
            return false;
        }
        installed = true;
        REX::INFO("Actor update hooks active, legacy stats {}", fnv_stats::HasActors());
        return true;
    }
}
