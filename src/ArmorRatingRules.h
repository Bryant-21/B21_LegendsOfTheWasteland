#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace b21lotw::armor_ratings
{
    // An ARMO of a conversion: its rating, its Physical resistance row, and whether it has an Energy row.
    struct Armor
    {
        std::uint16_t rating{};
        std::optional<std::uint32_t> physical;
        bool energy{};
    };

    // Older conversions kept the source's numbers: FO3's rating in hundredths of a percent (Vault 101
    // security 1200, where FO4's Vault-Tec security has 6), and FNV's damage threshold as a Physical row. The rating
    // FO4 armor of that kind has, against bullets and energy alike; none for an armor on FO4's scale already (frame
    // power armor and later conversions have an Energy row). Same scale as BACUP's legacy_armor_rating.
    constexpr std::optional<std::uint16_t> Corrected(const Armor& armor)
    {
        constexpr std::uint32_t kSmallestSourceRating = 100;
        constexpr std::uint32_t kPerPoint = 200;
        if (armor.energy || (!armor.physical && armor.rating < kSmallestSourceRating)) return std::nullopt;
        return static_cast<std::uint16_t>(std::max((armor.rating + kPerPoint - 1) / kPerPoint, std::min(armor.physical.value_or(0), 0xFFFFU)));
    }
}
