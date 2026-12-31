#pragma once

namespace b21lotw::fnv_stats
{
    using BaseValue = float (*)(const RE::ActorValueOwner*, const RE::ActorValueInfo&);
    bool LoadCatalogs();
    bool HasActors();
    void InvalidateCachedValue(RE::Actor* actor, const RE::ActorValueInfo& value);
    std::optional<float> GetBaseValue(RE::Actor* actor, const RE::ActorValueOwner* owner,
        const RE::ActorValueInfo& value, BaseValue original);
}