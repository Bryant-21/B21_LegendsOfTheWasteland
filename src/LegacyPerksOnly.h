#pragma once

namespace F4SE { class SerializationInterface; }

// Legends' system in FusionFramework's perk systems (fusionframework/PerkSystem.h, id "legends").
// Own: FO4 perk checks on mapped chains are answered from FNV/FO3 skills and perks (LegacyPerksOnlyRules.h),
// the engine-gate ranks go to the framework as grants. FO4 only: the same table backwards, so FNV/FO3 perk checks
// pass for the owned FO4 chain of the same name. The framework sets the FO4 perks and points aside.
namespace b21lotw::legacyperks
{
    // kGameDataReady, from skills::Install once the skill actor values are known.
    void Install();
    // Re-sends the engine-gate ranks the skills open now (any thread).
    void Update();
    // The co-save record of the pre-framework build (LPOB): its FO4 perks and points go back to the player.
    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length);
}
