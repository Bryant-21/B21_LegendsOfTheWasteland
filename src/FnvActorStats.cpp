#include "pch.h"
#include "FnvActorStats.h"
#include "FnvActorStatsRules.h"
#include "fusionframework/ActorValues.h"
#include "fusionframework/SourceTemplates.h"
#include "Catalog.h"

#include <nlohmann/json.hpp>

namespace b21lotw::fnv_stats
{
    namespace
    {
        struct Entry
        {
            RE::ActorValueInfo* marker{};
            Formula formula;
        };
        std::unordered_map<fusionframework::forms::TemplateKey, Entry, fusionframework::forms::TemplateKeyHash> actors;

        std::uint16_t Word(const nlohmann::json& value)
        {
            const int word = value.get<int>();
            if (word < 0 || word > 65535) throw std::runtime_error("Invalid legacy stat word");
            return static_cast<std::uint16_t>(word);
        }

        std::optional<float> StoredBaseValue(RE::Actor& actor, const RE::ActorValueInfo& value)
        {
            RE::BSAutoReadLock lock(actor.avStorage.avLock);
            for (const auto& [id, stored] : actor.avStorage.baseValues)
                if (id == value.GetFormID()) return stored;
            return std::nullopt;
        }

        void Load(const nlohmann::json& catalog, decltype(actors)& staged)
        {
            if (catalog.at("version").get<int>() != 1) throw std::runtime_error("Unsupported legacy stat catalog version");
            const auto sourceGame = catalog.at("source_game").get<std::string>();
            if (sourceGame != "fnv" && sourceGame != "fo3") throw std::runtime_error("Unsupported legacy stat source game");
            auto* marker = catalog::Require<RE::ActorValueInfo>(catalog.at("actor_level"), "legacy stat marker");
            for (const auto& row : catalog.at("actors")) {
                Entry entry{ marker };
                auto& formula = entry.formula;
                formula.health = Word(row.at("health"));
                formula.pcLevelMult = row.at("pc_level_mult").get<bool>();
                formula.fo3 = sourceGame == "fo3";
                formula.level = Word(row.at("level"));
                formula.minLevel = Word(row.at("min_level"));
                formula.maxLevel = Word(row.at("max_level"));
                const auto special = row.at("special").get<std::array<int, 7>>();
                for (std::size_t i = 0; i < special.size(); ++i) {
                    if (special[i] < 0 || special[i] > 255) throw std::runtime_error("Invalid legacy SPECIAL value");
                    formula.special[i] = static_cast<std::uint8_t>(special[i]);
                }
                formula.apBase = row.at("ap_base").get<float>();
                formula.apMult = row.at("ap_mult").get<float>();
                if (!std::isfinite(formula.apBase) || !std::isfinite(formula.apMult)) throw std::runtime_error("Invalid legacy AP formula");
                const fusionframework::forms::TemplateKey key{ catalog::Require<RE::TESNPC>(row.at("npc"), "legacy stat NPC"),
                    catalog::Require<RE::TESRace>(row.at("race"), "legacy stat race") };
                if (!staged.emplace(key, entry).second) throw std::runtime_error("Duplicate legacy actor stat assignment");
            }
        }
    }

    bool LoadCatalogs()
    {
        actors.clear();
        for (const auto& document : catalog::Load("LegacyStats")) {
            decltype(actors) staged;
            try {
                Load(document.json, staged);
                actors.merge(staged);
                if (!staged.empty()) REX::WARN("LegacyStats/{}: {} actors already assigned by another catalog", document.owner, staged.size());
            } catch (const std::exception& error) {
                REX::ERROR("LegacyStats/{}: {}; catalog skipped", document.owner, error.what());
            }
        }
        if (!actors.empty()) REX::INFO("Legacy actor stats loaded for {} actors", actors.size());
        return true;
    }

    bool HasActors() { return !actors.empty(); }

    void InvalidateCachedValue(RE::Actor* actor, const RE::ActorValueInfo& value)
    {
        const auto* values = RE::ActorValue::GetSingleton();
        if ((&value != values->health && &value != values->actionPoints) ||
            !actors.contains(fusionframework::forms::TemplateSource(actor, fusionframework::forms::TemplateCategory::Stats))) return;
        auto* cache = actor->currentProcess ? actor->currentProcess->cachedValues : nullptr;
        if (!cache) return;
        if (const auto index = fusionframework::actorvalues::FullCacheIndex(value); index >= 0) cache->actorValueCache[index].dirty = true;
        if (const auto index = fusionframework::actorvalues::PermanentCacheIndex(value); index >= 0)
            cache->permanentActorValueCache[index].dirty = true;
    }

    std::optional<float> GetBaseValue(RE::Actor* actor, const RE::ActorValueOwner* owner,
        const RE::ActorValueInfo& value, BaseValue original)
    {
        const auto found = actors.find(fusionframework::forms::TemplateSource(actor, fusionframework::forms::TemplateCategory::Stats));
        if (found == actors.end()) return std::nullopt;
        const auto& entry = found->second;
        const auto& formula = entry.formula;
        const auto* values = RE::ActorValue::GetSingleton();
        const std::array special{ values->strength, values->perception, values->endurance,
            values->charisma, values->intelligence, values->agility, values->luck };
        if (&value != values->health && &value != values->actionPoints &&
            std::find(special.begin(), special.end(), &value) == special.end()) return std::nullopt;
        // A kill reads the base health right before it pays, and saves keep the wrong value on creatures spawned from a list.
        if (auto* npc = actor->GetNPC(); npc && formula.pcLevelMult) {
            auto& data = npc->actorData;
            if (HoldsLevelMultiplier(formula, data.xpValueOffset)) data.xpValueOffset = LowestLevelXp(formula);
            // The same conversions made the multiplier the lowest and highest level too, which holds the creature at level 1000.
            if (data.calcLevelMin == formula.level && data.calcLevelMax == formula.level) {
                data.calcLevelMin = formula.minLevel;
                data.calcLevelMax = formula.maxLevel;
            }
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto level = SourceLevel(formula, static_cast<std::uint16_t>(player ? player->GetLevel() : 1));
        const float marker = original(owner, *entry.marker);
        const bool initialized = std::isfinite(marker) && marker >= 1.0F && marker <= 65536.0F;
        const auto previousLevel = initialized ? static_cast<std::uint16_t>(marker - 1.0F) : 0;
        if (!initialized || previousLevel != level) {
            actor->SetBaseActorValue(*entry.marker, static_cast<float>(level) + 1.0F);
            if (!initialized) {
                for (std::size_t i = 0; i < special.size(); ++i) actor->SetBaseActorValue(*special[i], formula.special[i]);
                actor->SetBaseActorValue(*values->health, Health(formula, level));
                actor->SetBaseActorValue(*values->actionPoints, ActionPoints(formula, formula.special[5]));
            } else {
                actor->SetBaseActorValue(*values->health, StoredBaseValue(*actor, *values->health).value_or(Health(formula, previousLevel)) + Health(formula, level) - Health(formula, previousLevel));
            }
        }
        if (&value == values->actionPoints) {
            return BaseActionPoints(formula, actor->GetActorValue(*values->agility), StoredBaseValue(*actor, value));
        }
        // The engine drops the stored health of player-levelled actors when they load, then derives its own from the converted level.
        if (&value == values->health && !StoredBaseValue(*actor, value)) return Health(formula, level);
        return original(owner, value);
    }
}