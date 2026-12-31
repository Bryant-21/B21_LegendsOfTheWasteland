#pragma once

#include <algorithm>
#include <cmath>

namespace b21lotw::fnv_radiation
{
    struct Settings
    {
        float accumulationRate{ 1.0F };
        float decayRate{ 0.01F };
        float reevaluationRate{ 2.0F };
        float playerMaxResistance{ 85.0F };
        float avoidThreshold{ 50.0F };
        bool operator==(const Settings&) const = default;
    };

    struct Cloud
    {
        float level{};
        float dissipation{};
        float radius{};
    };

    inline float Exposure(const Cloud& cloud, float age, float distance, float resistance, bool player, const Settings& settings)
    {
        if (cloud.dissipation <= 0 || cloud.radius <= 0 || distance < 0) {
            return 0;
        }
        const float envelope = std::max(0.0F, 1.0F - age / cloud.dissipation);
        const float falloff = std::clamp((cloud.radius - distance) / cloud.radius, 0.0F, 1.0F);
        const float cap = player ? settings.playerMaxResistance : 100.0F;
        return cloud.level * envelope * falloff * (1.0F - std::clamp(resistance, 0.0F, cap) * 0.01F);
    }

    // `submerged` and `feetThreshold` are shares of the body's height. The source games irradiate a wader from 0.01 on. The
    // game casts the water's contact spell itself from fFeetUnderwaterThreshold on.
    inline bool OnlySourceWades(float submerged, float feetThreshold)
    {
        return submerged >= 0.01F && submerged < feetThreshold;
    }

    inline float AdvanceTimer(float timer, float seconds, const Settings& settings)
    {
        return std::min(timer + seconds, settings.reevaluationRate + 1.0F);
    }

    inline bool AcceptExposure(float exposure, float timer, bool player, const Settings& settings)
    {
        return player ? exposure > 0 : timer > settings.reevaluationRate && exposure > settings.avoidThreshold;
    }

    inline float RadiationDelta(float exposure, float timer, float currentRads, const Settings& settings)
    {
        return std::max(-currentRads, timer * (exposure * settings.accumulationRate - std::abs(settings.decayRate)));
    }

    inline float HudMagnitude(float native, float exposure, bool hasNativeSources)
    {
        return exposure <= 0 ? native : (hasNativeSources ? native : 0.0F) + exposure;
    }
}