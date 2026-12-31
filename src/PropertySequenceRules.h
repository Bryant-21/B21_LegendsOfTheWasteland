#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace b21lotw::property_sequences
{
    inline bool MatchesPair(std::string_view pair, std::string_view clock, std::string_view sequence)
    {
        constexpr std::string_view pairPrefix = "B21PropertyPair_";
        constexpr std::string_view clockPrefix = "B21PropertyClock_";
        constexpr std::string_view sequencePrefix = "B21PropertySequence_";
        return pair.starts_with(pairPrefix) && pair.size() > pairPrefix.size() &&
               clock.starts_with(clockPrefix) && sequence.starts_with(sequencePrefix) &&
               pair.substr(pairPrefix.size()) == clock.substr(clockPrefix.size()) &&
               pair.substr(pairPrefix.size()) == sequence.substr(sequencePrefix.size());
    }

    inline std::optional<float> SequenceInputTime(float begin, float frequency, float clipTime, float cropStart)
    {
        if (!std::isfinite(begin) || !std::isfinite(frequency) || frequency <= 0.0F ||
            !std::isfinite(clipTime) || !std::isfinite(cropStart)) {
            return {};
        }
        const float time = begin / frequency + std::max(clipTime - cropStart, 0.0F);
        return std::isfinite(time) ? std::optional{ time } : std::nullopt;
    }
}