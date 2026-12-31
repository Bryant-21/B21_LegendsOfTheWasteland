#pragma once

#include "PropertySequences.h"
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace b21lotw::movement
{
    struct Key
    {
        float time;
        std::int32_t group;
        bool operator==(const Key&) const = default;
    };

    struct Clip
    {
        std::string animation;
        std::uint32_t sourceOrder;
        std::vector<Key> keys;
        bool operator==(const Clip&) const = default;
    };

    inline char PathCharacter(char value)
    {
        if (value == '/') {
            return '\\';
        }
        return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
    }

    inline bool SameAnimation(std::string_view left, std::string_view right)
    {
        if (left.size() != right.size()) {
            return false;
        }
        for (std::size_t index = 0; index < left.size(); ++index) {
            if (PathCharacter(left[index]) != PathCharacter(right[index])) {
                return false;
            }
        }
        return true;
    }

    inline std::vector<Clip> ReadClips(const nlohmann::json& rows)
    {
        if (!rows.is_array()) {
            throw std::runtime_error("Creature movement clips require an array");
        }
        std::vector<Clip> result;
        std::set<std::string> animations;
        for (const auto& row : rows) {
            const auto animation = row.at("animation").get<std::string>();
            if (!row.at("source_order").is_number_integer()) {
                throw std::runtime_error("Creature movement source order requires an integer");
            }
            const auto order = row.at("source_order").get<std::int64_t>();
            std::string canonical;
            for (const auto value : animation) {
                canonical.push_back(PathCharacter(value));
            }
            if (animation.empty() || animation.find('\0') != std::string::npos || !animations.insert(canonical).second ||
                order < 0 || order > (std::numeric_limits<std::uint32_t>::max)() || !row.at("keys").is_array()) {
                throw std::runtime_error("Invalid creature movement clip");
            }
            Clip clip{ animation, static_cast<std::uint32_t>(order), {} };
            for (const auto& key : row.at("keys")) {
                const auto time = key.at("time").get<float>();
                if (!key.at("group").is_number_integer()) {
                    throw std::runtime_error("Creature movement group requires an integer");
                }
                const auto group = key.at("group").get<std::int64_t>();
                if (!std::isfinite(time) || (group != 26 && group != 32)) {
                    throw std::runtime_error("Invalid creature movement key");
                }
                clip.keys.push_back({ time, static_cast<std::int32_t>(group) });
            }
            result.push_back(std::move(clip));
        }
        return result;
    }

    inline std::int32_t NextGroup(const Clip& clip, float localTime)
    {
        for (const auto& key : clip.keys) {
            if (key.time >= localTime) {
                return key.group;
            }
        }
        return 32;
    }

    inline std::int32_t OpeningGroup(std::span<const Clip> clips, std::span<const property_sequences::ClipSample> samples)
    {
        const Clip* selected{};
        float weight{};
        float time{};
        for (const auto& sample : samples) {
            if (!std::isfinite(sample.blendWeight) || sample.blendWeight <= 0.0F || !std::isfinite(sample.localTime)) {
                continue;
            }
            for (const auto& clip : clips) {
                const bool earlierSource = selected && (clip.sourceOrder < selected->sourceOrder ||
                    (clip.sourceOrder == selected->sourceOrder && (clip.animation < selected->animation ||
                        (clip.animation == selected->animation && sample.localTime < time))));
                if (SameAnimation(clip.animation, sample.animationName) &&
                    (!selected || sample.blendWeight > weight || (sample.blendWeight == weight && earlierSource))) {
                    selected = &clip;
                    weight = sample.blendWeight;
                    time = sample.localTime;
                }
            }
        }
        return selected ? NextGroup(*selected, time) : 32;
    }

    inline std::optional<std::int32_t> OpeningGateRefresh(std::optional<std::int32_t> attackActive,
        std::optional<std::int32_t> movementActive, std::int32_t group)
    {
        if (!attackActive || *attackActive != 0 || !movementActive) {
            return {};
        }
        return *movementActive != 0 ? group : 32;
    }
}