#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace b21lotw::legacy_weapon_ammo
{
    struct Profile
    {
        std::string weapon;
        std::uint8_t unitsPerShot;
    };

    inline std::vector<Profile> ReadCatalog(const nlohmann::json& data)
    {
        const auto sourceGame = data.at("source_game").get<std::string>();
        if (!data.at("version").is_number_integer() || data.at("version") != 1 ||
            (sourceGame != "fnv" && sourceGame != "fo3") || !data.at("weapons").is_array()) {
            throw std::runtime_error("Unsupported legacy weapon ammunition catalog");
        }
        std::vector<Profile> result;
        for (const auto& source : data.at("weapons")) {
            const auto weapon = source.at("weapon").get<std::string>();
            const auto& units = source.at("units_per_shot");
            if (!(weapon.size() > 7 && weapon[6] == ':') || !units.is_number_integer() ||
                units < 2 || units > 255) {
                throw std::runtime_error("Invalid legacy weapon ammunition profile");
            }
            result.push_back({ weapon, units.get<std::uint8_t>() });
        }
        return result;
    }

    constexpr std::uint32_t UnitsForShots(std::uint32_t shots, std::uint8_t unitsPerShot)
    {
        const auto units = static_cast<std::uint64_t>(shots) * unitsPerShot;
        const auto limit = static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max());
        return static_cast<std::uint32_t>(units > limit ? limit : units);
    }

    bool Install();
}
