#pragma once

#include <span>
#include <string_view>

namespace b21lotw::property_sequences
{
    struct ClipSample
    {
        std::string_view animationName;
        float localTime;
        float blendWeight;
        float motionWeight;
        float cropStart;
    };

    using ClipPredicate = bool (*)(void* character);
    using ClipObserver = void (*)(void* character, std::span<const ClipSample> samples);

    void RegisterClipObserver(ClipPredicate accepts, ClipObserver observe);
    bool Install();
}