#pragma once
// FNV / FO3 skill and perk progression rules, engine-free. Sources: the GECK wiki's GameSetting tables for the engine
// defaults, FalloutNV.esm / Fallout3.esm for the values they override.
// - Initial skill = fAVDSkill<Skill>Base 2 + governing SPECIAL x fAVDSkillPrimaryBonusMult 2
//   + Ceil(Luck x fAVDSkillLuckBonusMult 0.5) (wiki "Derived Skill Settings"; both ESMs keep the bases at 2).
// - Tag skill + fAVDTagSkillBonus 15 (both ESMs); iSkillPointsTagSkillMult 1 (wiki default) so a point is a point.
// - Skill points per level: FO3 (permanent INT - 1) x iLevelUpSkillPointsInterval 1 + iLevelUpSkillPointsBase 11
//   (both ESMs) = 10 + INT. FNV 10 + INT x 0.5, odd INT's half point carried to the next level (Fallout Wiki "Skill
//   rate" / "Fallout: New Vegas skills"; hard-coded in FNV, the GMSTs are unused there).
// - XP: level 2 costs 200, every later level iXPBumpBase 150 more (both ESMs; FO4's is 75). FO4's curve stays, so a FO4
//   level pays the points its XP would earn on the source curve.
// - Perks every iLevelsPerPerk levels: FNV 2 (wiki GameSetting table), FO3 1 (FO3's behaviour; its ESM does not set it).
// - Skill books: FNV fBookPerkBonus 3 (FalloutNV.esm). FO3 books give 1 (FO3's behaviour; its ESM has no
//   fBookPerkBonus). Comprehension stays a perk entry point (FO4's book bonus).
// - Weapon damage x (fDamageSkillBase 0.5 + fDamageSkillMult 0.5 x skill / 100) (both ESMs; wiki damage formula).
// - Skills cap at 100; 3 tag skills; FNV allows 2 traits, FO3 has none.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace b21lotw::skills
{
    enum class Ruleset : std::int32_t { kNone = 0, kFnv = 1, kFo3 = 2 };

    inline constexpr std::size_t kSkillCount = 14;
    // Slots: the legacy actor-value order from 32 (AVBarter 0004B0 .. AVUnarmed 0004BD).
    enum Slot : std::size_t {
        kBarter, kBigGuns, kEnergyWeapons, kExplosives, kLockpick, kMedicine, kMeleeWeapons,
        kRepair, kScience, kGuns, kSneak, kSpeech, kSurvival, kUnarmed
    };
    enum Special : std::size_t { kStrength, kPerception, kEndurance, kCharisma, kIntelligence, kAgility, kLuck };

    // The SPECIAL each skill derives from (FNV/FO3 character creation).
    inline constexpr std::array<Special, kSkillCount> kGoverning{
        kCharisma, kEndurance, kPerception, kPerception, kPerception, kIntelligence, kStrength,
        kIntelligence, kIntelligence, kAgility, kAgility, kCharisma, kEndurance, kEndurance
    };

    inline constexpr float kSkillBase = 2.0F;
    inline constexpr float kPrimaryBonusMult = 2.0F;
    inline constexpr float kLuckBonusMult = 0.5F;
    inline constexpr float kTagBonus = 15.0F;
    inline constexpr float kMaxSkill = 100.0F;
    inline constexpr float kXpBase = 200.0F;
    inline constexpr float kXpBump = 150.0F;
    inline constexpr std::int32_t kTagSkills = 3;
    inline constexpr float kDamageSkillBase = 0.5F;
    inline constexpr float kDamageSkillMult = 0.5F;

    // Both rulesets use FNV's 13 skills: Guns covers FO3's Small Guns and Big Guns, and Survival is always there.
    constexpr bool Used(Ruleset ruleset, std::size_t slot)
    {
        return slot < kSkillCount && ruleset != Ruleset::kNone && slot != kBigGuns;
    }

    constexpr std::int32_t MaxTraits(Ruleset ruleset) { return ruleset == Ruleset::kFnv ? 2 : 0; }
    constexpr std::int32_t LevelsPerPerk(Ruleset ruleset) { return ruleset == Ruleset::kFnv ? 2 : 1; }
    constexpr float BookPoints(Ruleset ruleset) { return ruleset == Ruleset::kFnv ? 3.0F : 1.0F; }

    // The base value before any spent point: from the governing SPECIAL and Luck, plus the tag bonus.
    inline float InitialSkill(float governing, float luck, bool tagged)
    {
        return kSkillBase + governing * kPrimaryBonusMult + std::ceil(luck * kLuckBonusMult) + (tagged ? kTagBonus : 0.0F);
    }

    // The base value to write for a skill before its permanent modifiers (bonus; perks, traits, books, bobbleheads):
    // both together stop at the cap. What the cap hides comes back when the bonus goes.
    inline float CappedBase(float learned, float bonus)
    {
        return std::min(learned, std::max(0.0F, kMaxSkill - bonus));
    }

    // FNV / FO3 levels gained at `xp`, with the fraction: n in xp = kXpBase n + kXpBump n (n - 1) / 2.
    inline float SourceLevelsGained(float xp)
    {
        constexpr float linear = kXpBase - kXpBump / 2.0F;
        return (std::sqrt(linear * linear + 2.0F * kXpBump * xp) - linear) / kXpBump;
    }

    // Skill points for the XP between two FO4 levels. A FO4 level costs less XP than a FNV / FO3 one, so it pays only that
    // share of a source level; the difference of running totals keeps the fractions. `bonus` is per source level (Educated).
    inline std::int32_t SkillPointsForXp(Ruleset ruleset, std::int32_t intelligence, float bonus, float previousXp, float xp)
    {
        if (ruleset == Ruleset::kNone) return 0;
        const float perLevel = 10.0F + bonus +
                               (ruleset == Ruleset::kFo3 ? static_cast<float>(intelligence) : std::min(intelligence, 10) * 0.5F);
        return static_cast<std::int32_t>(std::floor(perLevel * SourceLevelsGained(xp)) - std::floor(perLevel * SourceLevelsGained(previousXp)));
    }

    constexpr bool PerkAtLevel(Ruleset ruleset, std::int32_t newLevel)
    {
        return ruleset != Ruleset::kNone && newLevel > 1 && newLevel % LevelsPerPerk(ruleset) == 0;
    }

    // The perks of the levels after `from`, up to `to` (from >= 1).
    constexpr std::int32_t PerksForLevels(Ruleset ruleset, std::uint32_t from, std::uint32_t to)
    {
        std::int32_t perks = 0;
        for (auto level = from + 1; level <= to; ++level) perks += PerkAtLevel(ruleset, static_cast<std::int32_t>(level));
        return perks;
    }

    inline float WeaponDamageFactor(float skill)
    {
        return kDamageSkillBase + kDamageSkillMult * std::clamp(skill, 0.0F, kMaxSkill) / 100.0F;
    }

    // Spending points[slot] on each skill: valid when every entry is non-negative, goes to a used skill, the
    // total fits `unspent`, and no skill passes the cap from `base`.
    inline bool CanAllocate(Ruleset ruleset, const std::array<std::int32_t, kSkillCount>& points,
                            const std::array<float, kSkillCount>& base, std::int32_t unspent)
    {
        std::int32_t total = 0;
        for (std::size_t slot = 0; slot < kSkillCount; ++slot) {
            if (points[slot] < 0 || (points[slot] > 0 && !Used(ruleset, slot))) return false;
            if (points[slot] > 0 && base[slot] + static_cast<float>(points[slot]) > kMaxSkill) return false;
            total += points[slot];
        }
        return total <= unspent;
    }

    // Tag skills: exactly kTagSkills distinct used slots.
    inline bool ValidTags(Ruleset ruleset, const std::int32_t* slots, std::uint32_t count)
    {
        if (!slots || count != static_cast<std::uint32_t>(kTagSkills)) return false;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (slots[i] < 0 || !Used(ruleset, static_cast<std::size_t>(slots[i]))) return false;
            for (std::uint32_t j = 0; j < i; ++j)
                if (slots[j] == slots[i]) return false;
        }
        return true;
    }

    // An alternate start id picks the ruleset; any other start leaves the system off.
    inline Ruleset RulesetForStart(const char* start)
    {
        const std::string_view id = start ? start : "";
        if (id == "legends.fnv") return Ruleset::kFnv;
        if (id == "legends.fo3") return Ruleset::kFo3;
        return Ruleset::kNone;
    }

    // A save with no ruleset (it never used a Legends start) adopts the configured Legends start's, else FNV's.
    inline Ruleset RulesetForUnsetSave(const char* start)
    {
        const auto ruleset = RulesetForStart(start);
        return ruleset == Ruleset::kNone ? Ruleset::kFnv : ruleset;
    }
}
