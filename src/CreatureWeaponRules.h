#pragma once

#include "CreatureMovementRules.h"
#include "CreatureAimBankRules.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace b21lotw::weapons
{
    enum class AttackKind { Natural, Melee, Ranged };

    struct GraphGate
    {
        std::string name;
        std::int32_t value;
        bool movementOpening{};

        bool operator==(const GraphGate&) const = default;
    };

    struct Attack
    {
        std::string event;
        AttackKind kind;
        std::uint32_t equipIndex;
        std::vector<std::string> weapons;
        std::optional<GraphGate> graphGate;
        std::optional<std::int32_t> aimBank;
    };

    struct Actor
    {
        std::string npc;
        std::string race;
        std::vector<Attack> attacks;
        std::vector<movement::Clip> movement;
    };

    inline bool IsFormKey(const std::string& value)
    {
        if (value.size() < 8 || value[6] != ':') {
            return false;
        }
        bool nonzero{};
        for (std::size_t index = 0; index < 6; ++index) {
            const char ch = value[index];
            if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'))) {
                return false;
            }
            nonzero |= ch != '0';
        }
        return nonzero && value.find_first_of("/\\:", 7) == std::string::npos && value.find('\0') == std::string::npos;
    }

    inline std::vector<Actor> ReadCatalog(const nlohmann::json& data)
    {
        if (data.at("version").get<int>() != 1 || !data.at("actors").is_array()) {
            throw std::runtime_error("Unsupported creature weapon catalog");
        }
        std::vector<Actor> result;
        for (const auto& entry : data.at("actors")) {
            Actor actor{ entry.at("npc").get<std::string>(), entry.at("race").get<std::string>(), {}, {} };
            if (!IsFormKey(actor.npc) || !IsFormKey(actor.race) || !entry.at("attacks").is_array()) {
                throw std::runtime_error("Invalid creature weapon actor");
            }
            std::set<std::string> events;
            if (entry.contains("movement")) {
                actor.movement = movement::ReadClips(entry.at("movement"));
            }
            for (const auto& row : entry.at("attacks")) {
                const auto kind = row.at("kind").get<std::string>();
                if (kind != "natural" && kind != "melee" && kind != "ranged") {
                    throw std::runtime_error("Invalid creature attack kind");
                }
                if (!row.at("equip_index").is_number_integer()) {
                    throw std::runtime_error("Creature equip index requires an integer value");
                }
                const auto index = row.at("equip_index").get<std::int64_t>();
                Attack attack{ row.at("event").get<std::string>(),
                    kind == "natural" ? AttackKind::Natural : kind == "melee" ? AttackKind::Melee : AttackKind::Ranged,
                    static_cast<std::uint32_t>(index), row.at("weapons").get<std::vector<std::string>>(), {} };
                if (index < 0 || index >= 16 || attack.event.empty() || attack.event.find('\0') != std::string::npos ||
                    !events.insert(attack.event).second || (attack.weapons.empty() != (attack.kind == AttackKind::Natural))) {
                    throw std::runtime_error("Invalid creature weapon attack contract");
                }
                std::set<std::string> weapons;
                for (const auto& weapon : attack.weapons) {
                    if (!IsFormKey(weapon) || !weapons.insert(weapon).second) {
                        throw std::runtime_error("Invalid or duplicate creature attack weapon");
                    }
                }
                if (row.contains("graph_gate") && !row.at("graph_gate").is_null()) {
                    const auto& gate = row.at("graph_gate");
                    const auto name = gate.at("name").get<std::string>();
                    if (!gate.at("value").is_number_integer()) {
                        throw std::runtime_error("Creature attack graph gate requires an integer value");
                    }
                    const auto value = gate.at("value").get<std::int64_t>();
                    if (name.empty() || name.find('\0') != std::string::npos ||
                        value < (std::numeric_limits<std::int32_t>::min)() || value > (std::numeric_limits<std::int32_t>::max)()) {
                        throw std::runtime_error("Invalid creature attack graph gate");
                    }
                    attack.graphGate = GraphGate{ name, static_cast<std::int32_t>(value), gate.value("movement_opening", false) };
                }
                if (row.contains("aim_bank") && !row.at("aim_bank").is_null()) {
                    if (!row.at("aim_bank").is_number_integer()) {
                        throw std::runtime_error("Source aim bank requires an integer value");
                    }
                    const auto bank = row.at("aim_bank").get<std::int64_t>();
                    if (bank < 1 || bank > 11) { throw std::runtime_error("Invalid source aim bank"); }
                    attack.aimBank = static_cast<std::int32_t>(bank);
                }
                actor.attacks.push_back(std::move(attack));
            }
            result.push_back(std::move(actor));
        }
        return result;
    }

    inline bool AllowsEquipment(AttackKind kind, std::span<const std::uint32_t> weapons,
        std::uint32_t equipped, std::uint32_t unarmed)
    {
        switch (kind) {
        case AttackKind::Natural:
            return equipped == 0 || equipped == unarmed;
        case AttackKind::Melee:
            return std::find(weapons.begin(), weapons.end(), equipped) != weapons.end();
        case AttackKind::Ranged:
            return false;
        }
        return false;
    }

    inline bool AllowsGraphGate(const std::optional<GraphGate>& gate, std::optional<std::int32_t> actual)
    {
        return !gate || (actual && *actual == gate->value);
    }

    inline float PitchToTarget(float x, float y, float z, float fallback)
    {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || (x == 0.0F && y == 0.0F && z == 0.0F)) {
            return fallback;
        }
        return -std::atan2(z, std::hypot(x, y));
    }
}