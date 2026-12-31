#pragma once

#include <algorithm>
#include <span>

namespace b21lotw::fnv_imagespace
{
    struct CurvePoint
    {
        float time;
        float value;
    };

    inline float Evaluate(std::span<const CurvePoint> curve, float age)
    {
        if (age <= curve.front().time) {
            return curve.front().value;
        }
        for (std::size_t i = 1; i < curve.size(); ++i) {
            if (age < curve[i].time) {
                const auto& left = curve[i - 1];
                const auto& right = curve[i];
                return left.value + (right.value - left.value) * (age - left.time) / (right.time - left.time);
            }
        }
        return curve.back().value;
    }

    inline float ApplyMultiplier(float current, float multiplier, float strength)
    {
        return current - (current - current * multiplier) * strength;
    }

    inline void ApplyLuminancePivot(float multiplier, float& contrast, float& brightness)
    {
        if (multiplier == 1.0F) {
            return;
        }
        const float adjustedContrast = 1.0F - multiplier + multiplier * contrast;
        brightness *= contrast / adjustedContrast;
        contrast = adjustedContrast;
    }
}