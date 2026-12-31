#pragma once
// FusionFramework [PerkSystem] legends = "own": the FO4 perk chains a legacy character's FNV/FO3 skills and perks stand in for, so FO4
// content gated on FO4 perks (weapon / armor mod recipes, locks, terminals, perk dialogue) still opens. Chains and
// ranks match Tales' table (B21_TalesFromAppalachia src/PerkCardVanillaGates.h): only chains no vanilla effect
// condition reads, so answering HasPerk for them doubles nothing. Converted FNV/FO3 content itself never tests FO4 perks.
#include "SkillRules.h"
#include "fusionframework/PerkGates.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace b21lotw::skills
{
    inline constexpr std::size_t kNoSkill = kSkillCount;

    struct Fo4Gate
    {
        std::string_view name;
        std::array<std::string_view, 5> ranks;  // the FO4 chain, rank order
        std::size_t skill;                      // kNoSkill: perks only
        std::array<std::string_view, 2> perks;  // FNV.esm / FO3.esm perks of the same name
        // An entry-point or engine gate (SetPlayerGateLockpick / SetPlayerGateHacking, supply lines): the rank perks
        // are really added. Every other chain only answers HasPerk / DialogueHasPerk.
        bool grant;
    };

    inline constexpr std::array<Fo4Gate, 36> kFo4Gates{{
        {"GunNut01", {"04A0DA:Fallout4.esm", "04A0DB:Fallout4.esm", "04A0DC:Fallout4.esm", "16578E:Fallout4.esm"}, kRepair, {"04494E:FO3.esm"}, false},
        {"Armorer01", {"04B254:Fallout4.esm", "04B255:Fallout4.esm", "04B256:Fallout4.esm", "1797EA:Fallout4.esm"}, kRepair, {}, false},
        {"Blacksmith01", {"04B253:Fallout4.esm", "04B26A:Fallout4.esm", "0264D8:Fallout4.esm"}, kRepair, {}, false},
        {"Science01", {"0264D9:Fallout4.esm", "0264DA:Fallout4.esm", "0264DB:Fallout4.esm", "16578F:Fallout4.esm"}, kScience, {}, false},
        {"RoboticsExpert01", {"04D889:Fallout4.esm", "065E64:Fallout4.esm", "1ACF96:Fallout4.esm"}, kScience, {"031DC2:FNV.esm"}, false},
        {"DemolitionExpert01", {"04C923:Fallout4.esm", "04C924:Fallout4.esm", "04C925:Fallout4.esm", "065E13:Fallout4.esm"}, kExplosives, {"031DAB:FNV.esm"}, false},
        {"Chemist01", {"0E36FF:Fallout4.esm", "0E3700:Fallout4.esm", "0E3701:Fallout4.esm", "1D2458:Fallout4.esm"}, kMedicine, {"09982D:FNV.esm"}, false},
        {"Medic01", {"04C926:Fallout4.esm", "06FA1C:Fallout4.esm", "06FA1D:Fallout4.esm", "065E35:Fallout4.esm"}, kMedicine, {}, false},
        {"CapCollector01", {"1D2456:Fallout4.esm", "0D75E2:Fallout4.esm", "1D2457:Fallout4.esm"}, kBarter, {}, false},
        {"LocalLeader01", {"04D88D:Fallout4.esm", "1D2468:Fallout4.esm"}, kSpeech, {}, true},
        {"Locksmith01", {"0523FF:Fallout4.esm", "052400:Fallout4.esm", "052401:Fallout4.esm"}, kLockpick, {}, true},
        {"Hacker01", {"052403:Fallout4.esm", "052404:Fallout4.esm", "052405:Fallout4.esm"}, kScience, {}, true},
        {"ActionBoy01", {"04D869:Fallout4.esm", "065DF5:Fallout4.esm", "034E7F:DLCCoast.esm"}, kNoSkill, {"031DBA:FNV.esm"}, false},
        {"ActionGirl01", {"04D872:Fallout4.esm", "065DF6:Fallout4.esm", "034E80:DLCCoast.esm"}, kNoSkill, {"07B202:FNV.esm"}, false},
        {"AnimalFriend01", {"01E67F:Fallout4.esm", "04A0D9:Fallout4.esm", "1D2450:Fallout4.esm"}, kNoSkill, {"031DB5:FNV.esm"}, false},
        {"BetterCriticals01", {"04D87A:Fallout4.esm", "065E03:Fallout4.esm", "065E04:Fallout4.esm"}, kNoSkill, {"031DBB:FNV.esm"}, false},
        {"BloodyMessPerk01", {"04A0BB:Fallout4.esm", "1D2453:Fallout4.esm", "1D2454:Fallout4.esm", "1F418E:Fallout4.esm"}, kNoSkill, {"094EBA:FNV.esm"}, false},
        {"Cannibal01", {"04B259:Fallout4.esm", "1D1A62:Fallout4.esm", "1D1A63:Fallout4.esm"}, kNoSkill, {"094EBC:FNV.esm"}, false},
        {"ChemResistant01", {"04A0D5:Fallout4.esm", "065E0C:Fallout4.esm"}, kNoSkill, {"099827:FNV.esm"}, false},
        {"Commando01", {"04A0C5:Fallout4.esm", "04A0C6:Fallout4.esm", "04A0C7:Fallout4.esm", "06FA24:Fallout4.esm", "065E0D:Fallout4.esm"}, kNoSkill, {"099828:FNV.esm"}, false},
        {"ConcentratedFire01", {"04D890:Fallout4.esm", "1D2459:Fallout4.esm", "1D245A:Fallout4.esm"}, kNoSkill, {"044CAF:FNV.esm"}, false},
        {"FortuneFinder01", {"04C942:Fallout4.esm", "1ACF98:Fallout4.esm", "1ACF99:Fallout4.esm", "215CD4:Fallout4.esm"}, kNoSkill, {"031DE3:FNV.esm"}, false},
        {"GrimReaperSprint01", {"04D8A2:Fallout4.esm", "065E3E:Fallout4.esm", "065E3F:Fallout4.esm"}, kNoSkill, {"099834:FNV.esm"}, false},
        {"Gunslinger01", {"04A09F:Fallout4.esm", "04A0A9:Fallout4.esm", "04A0AA:Fallout4.esm", "06FA1E:Fallout4.esm", "065E24:Fallout4.esm"}, kNoSkill, {"094EBB:FNV.esm"}, false},
        {"IronFist01", {"01DAFE:Fallout4.esm", "01DAFF:Fallout4.esm", "01DB00:Fallout4.esm", "065E42:Fallout4.esm", "065E43:Fallout4.esm"}, kNoSkill, {"031DDB:FO3.esm"}, false},
        {"LifeGiver01", {"04A0CF:Fallout4.esm", "1D2465:Fallout4.esm", "1D2467:Fallout4.esm"}, kNoSkill, {"031DB1:FNV.esm"}, false},
        {"MisterSandman01", {"04B258:Fallout4.esm", "1D2490:Fallout4.esm", "1D2491:Fallout4.esm"}, kNoSkill, {"031DAD:FNV.esm"}, false},
        {"MysteriousStranger01", {"04C929:Fallout4.esm", "1D2493:Fallout4.esm", "1D2494:Fallout4.esm", "029B26:DLCNukaWorld.esm"}, kNoSkill, {"031DBC:FNV.esm"}, false},
        {"NerdRage01", {"04D886:Fallout4.esm", "065E37:Fallout4.esm", "065E38:Fallout4.esm"}, kNoSkill, {"044CA7:FNV.esm"}, false},
        {"Ninja01", {"04D8A6:Fallout4.esm", "0E3704:Fallout4.esm", "0E3705:Fallout4.esm"}, kNoSkill, {"031DCC:FNV.esm"}, false},
        {"RadResistant01", {"1D2479:Fallout4.esm", "1D247A:Fallout4.esm", "1D247B:Fallout4.esm", "0423A4:DLCCoast.esm"}, kNoSkill, {"031DA9:FNV.esm"}, false},
        {"Scrounger01", {"04A0B0:Fallout4.esm", "1ACF9A:Fallout4.esm", "1ACF9B:Fallout4.esm", "1EB99C:Fallout4.esm"}, kNoSkill, {"031DAA:FNV.esm"}, false},
        {"Sniper01", {"04C92A:Fallout4.esm", "04C92B:Fallout4.esm", "04C92C:Fallout4.esm"}, kNoSkill, {"031DB4:FNV.esm"}, false},
        {"SolarPowered01", {"04D8A7:Fallout4.esm", "1D2484:Fallout4.esm", "1D2485:Fallout4.esm"}, kNoSkill, {"031DC5:FNV.esm"}, false},
        {"StrongBack01", {"04B24E:Fallout4.esm", "065E5B:Fallout4.esm", "065E5C:Fallout4.esm", "1D2489:Fallout4.esm", "0423A3:DLCCoast.esm"}, kNoSkill, {"031DDE:FNV.esm"}, false},
        {"Toughness01", {"04A0AB:Fallout4.esm", "04A0AE:Fallout4.esm", "04A0AF:Fallout4.esm", "065E5D:Fallout4.esm", "065E5E:Fallout4.esm"}, kNoSkill, {"031DE0:FNV.esm"}, false},
    }};

    // Kept through the strip: the legacy perk runtime ability (B21_LotW_LegacyPerkEffect: FNV Mysterious Stranger,
    // Long Haul) adds these while the FNV perk is held and removes them itself.
    inline constexpr std::array<std::string_view, 2> kRuntimeGranted{"04C929:Fallout4.esm", "1D2489:Fallout4.esm"};

    using fusionframework::perkgates::PerkRanks;
    using fusionframework::perkgates::SkillRanks;

    constexpr unsigned ChainLength(const Fo4Gate& gate)
    {
        return static_cast<unsigned>(std::ranges::count_if(gate.ranks, [](std::string_view rank) { return !rank.empty(); }));
    }
}
