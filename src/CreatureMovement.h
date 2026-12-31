#pragma once

#include "CreatureMovementRules.h"
#include <unordered_map>

namespace RE { class TESRace; }

namespace b21lotw::movement
{
    struct Profile
    {
        std::vector<Clip> clips;
        std::vector<std::string> openingGates;
        bool operator==(const Profile&) const = default;
    };

    void Register(std::unordered_map<const RE::TESRace*, Profile> races);
}