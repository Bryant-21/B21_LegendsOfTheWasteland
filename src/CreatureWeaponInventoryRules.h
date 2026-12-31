#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

namespace b21lotw::weapons::inventory
{
    inline bool AllowsCandidate(bool scoped, bool weapon, std::span<const std::uint32_t> admitted,
        std::uint32_t item, std::uint32_t unarmed)
    {
        return !scoped || !weapon || (unarmed != 0 && item == unarmed) ||
            std::find(admitted.begin(), admitted.end(), item) != admitted.end();
    }
}