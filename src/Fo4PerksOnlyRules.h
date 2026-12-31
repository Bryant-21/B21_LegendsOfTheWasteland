#pragma once
// FusionFramework [PerkSystem] legends = "fo4": a legacy character plays with Fallout 4's SPECIAL and perk chart only. Converted FNV/FO3
// content reads skills as the legacy skill actor values (CTDA GetActorValue / GetBaseActorValue /
// GetPermanentActorValue rows, B21_LotW_Skills getters in converted Papyrus, recipe requirements, speech challenge
// chances), so Legends writes each skill's base value from FO4 stats instead of FNV/FO3 skill points:
//   skill = 2 + 2 x governing SPECIAL + Ceil(Luck / 2)  (FNV's initial skill, SkillRules.h)
//         + (level - 1)                                (FNV's ~13 points a level spread over its 13 skills)
//         + 20 x tier                                  (the best mapped FO4 perk chain, its ranks scaled to 0..4)
//         + points quests gave (ModPCSkill), capped at 100; books and magazines stay modifiers on top.
// Tier 4 is worth 80, so a maxed chain reaches FNV's Very Hard 100 with any average SPECIAL by mid levels.
#include "SkillRules.h"
#include "fusionframework/PerkGates.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace b21lotw::skills
{
    inline constexpr float kTierPoints = 20.0F;

    // Rank-1 perks (Fallout4.esm) of the FO4 chains that stand for each skill slot; the runtime follows nextPerk.
    inline constexpr std::array<std::array<std::string_view, 4>, kSkillCount> kFo4SkillChains{{
        /* Barter */ {"1D2456:Fallout4.esm"},                                                                   // Cap Collector
        /* BigGuns */ {"04A0D6:Fallout4.esm"},                                                                  // Heavy Gunner
        /* EnergyWeapons */ {"0264D9:Fallout4.esm", "04A0B6:Fallout4.esm", "04A09F:Fallout4.esm", "04A0C5:Fallout4.esm"},  // Science!, Rifleman, Gunslinger, Commando
        /* Explosives */ {"04C923:Fallout4.esm"},                                                               // Demolition Expert
        /* Lockpick */ {"0523FF:Fallout4.esm"},                                                                 // Locksmith
        /* Medicine */ {"04C926:Fallout4.esm", "0E36FF:Fallout4.esm"},                                          // Medic, Chemist
        /* MeleeWeapons */ {"04A0B5:Fallout4.esm"},                                                             // Big Leagues
        /* Repair */ {"04A0DA:Fallout4.esm", "04B254:Fallout4.esm", "04B253:Fallout4.esm"},                     // Gun Nut, Armorer, Blacksmith
        /* Science */ {"052403:Fallout4.esm", "0264D9:Fallout4.esm"},                                           // Hacker, Science!
        /* Guns */ {"04A09F:Fallout4.esm", "04A0B6:Fallout4.esm", "04A0C5:Fallout4.esm", "04A0D6:Fallout4.esm"},  // Gunslinger, Rifleman, Commando, Heavy Gunner
        /* Sneak */ {"04C935:Fallout4.esm", "04D8A6:Fallout4.esm"},                                             // Sneak, Ninja
        /* Speech */ {"04D88D:Fallout4.esm", "019AA3:Fallout4.esm", "04A0D4:Fallout4.esm", "1D02B5:Fallout4.esm"},  // Local Leader, Lady Killer, Black Widow, Intimidation
        /* Survival */ {"04A0B9:Fallout4.esm"},                                                                 // Lead Belly
        /* Unarmed */ {"01DAFE:Fallout4.esm"},                                                                  // Iron Fist
    }};

    using fusionframework::perkgates::PerkTier;

    inline float Fo4ModeSkill(float governing, float luck, std::int32_t level, unsigned tier, float questPoints)
    {
        const float growth = static_cast<float>(std::max(level, 1) - 1);
        return std::min(kMaxSkill, InitialSkill(governing, luck, false) + growth + kTierPoints * static_cast<float>(tier) + questPoints);
    }
}
