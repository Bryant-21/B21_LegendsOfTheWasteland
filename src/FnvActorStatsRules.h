#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>

namespace b21lotw::fnv_stats
{
    struct Formula
    {
        std::uint16_t health{};
        bool pcLevelMult{};
        bool fo3{};
        std::uint16_t level{};
        std::uint16_t minLevel{};
        std::uint16_t maxLevel{};
        std::array<std::uint8_t, 7> special{};
        float apBase{};
        float apMult{};
    };

    inline std::uint16_t SourceLevel(const Formula& formula, std::uint16_t playerLevel)
    {
        if (!formula.pcLevelMult) return formula.level;
        const float multiplier = static_cast<float>(formula.level) / 1000.0F;
        const double scaled = formula.fo3 ? static_cast<double>(multiplier * playerLevel) : static_cast<double>(multiplier) * playerLevel;
        const auto level = static_cast<std::uint16_t>(static_cast<std::uint32_t>(scaled));
        if (formula.minLevel > 0 && level < formula.minLevel) return formula.minLevel;
        if (formula.maxLevel > 0 && level > formula.maxLevel) return formula.maxLevel;
        return level;
    }

    // Conversions up to BACUP 1.0.4 took a player-levelled creature's multiplier (1000 = the player's level) for its level and
    // made that its experience.
    inline bool HoldsLevelMultiplier(const Formula& formula, std::int16_t xp)
    {
        return formula.pcLevelMult && xp == formula.level && xp > formula.minLevel;
    }

    // Same as BACUP's xp_level: creatures pay their level, player-levelled ones their lowest.
    inline std::int16_t LowestLevelXp(const Formula& formula)
    {
        return static_cast<std::int16_t>(std::clamp<int>(formula.minLevel, 1, std::numeric_limits<std::int16_t>::max()));
    }

    inline float Health(const Formula& formula, std::uint16_t level)
    {
        const int signedLevel = level < 0x8000 ? level : static_cast<int>(level) - 0x10000;
        const int scale = formula.pcLevelMult ? std::max(signedLevel, 1) : 1;
        return static_cast<float>(static_cast<std::uint16_t>(static_cast<std::uint32_t>(formula.health) * scale));
    }

    inline float ActionPoints(const Formula& formula, float agility)
    {
        return formula.apBase + formula.apMult * std::clamp(agility, 1.0F, 10.0F);
    }

    inline float BaseActionPoints(const Formula& formula, float agility, std::optional<float> stored)
    {
        const float derived = ActionPoints(formula, agility);
        return stored ? *stored + derived - ActionPoints(formula, formula.special[5]) : derived;
    }
}