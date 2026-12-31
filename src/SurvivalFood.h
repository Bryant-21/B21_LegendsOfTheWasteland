#pragma once

#include <cstdint>

// Fallout 4's Survival counts what the player eats by its price. Converted food keeps the source's price, so the script gets
// New Vegas' Hardcore amounts instead, and the items get the keywords the script sorts them by.
namespace b21lotw::survival_food
{
    void Apply();
    // The number Survival counts for a converted item, -1 for any other.
    std::int32_t ValueOf(std::uint32_t formID);
}
