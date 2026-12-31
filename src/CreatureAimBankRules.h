#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <span>

namespace b21lotw::weapons
{
    struct EquippedAimBank
    {
        std::uint32_t equipIndex;
        std::uint32_t weapon;
        std::int32_t bank;
        bool natural;
    };

    inline std::int32_t SelectAimBank(std::span<const EquippedAimBank> equipped,
        std::optional<std::uint32_t> currentAimOwner, std::int32_t previous, bool drawn)
    {
        if (!drawn) { return 0; }
        if (currentAimOwner && (*currentAimOwner >> 8) != 0) {
            for (const auto& slot : equipped) {
                if ((slot.weapon << 8 | slot.equipIndex) == *currentAimOwner) {
                    return slot.bank;
                }
            }
            return 0;
        }
        const bool hasWeapon = std::any_of(equipped.begin(), equipped.end(), [](const auto& slot) { return !slot.natural; });
        std::set<std::int32_t> banks;
        for (const auto& slot : equipped) {
            if (!hasWeapon || !slot.natural) { banks.insert(slot.bank); }
        }
        if (previous != 0 && banks.contains(previous)) { return previous; }
        return banks.size() == 1 ? *banks.begin() : 0;
    }
}