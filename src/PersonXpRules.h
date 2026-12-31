#pragma once

namespace b21lotw::person_xp
{
    // Half of what New Vegas and Fallout 3 pay for a person of this level (their level steps cost twice Fallout 4's), never
    // below the level itself, which is what converted creatures pay. Same as BACUP's legacy_person_xp.
    constexpr std::int16_t ForLevel(std::uint16_t level)
    {
        const int reward = level <= 1 ? 5 : level <= 7 ? 10 : level <= 10 ? 15 : 25;
        return static_cast<std::int16_t>(std::clamp<int>(level, reward, std::numeric_limits<std::int16_t>::max()));
    }
}
