#pragma once

namespace F4SE { class SerializationInterface; }
namespace RE::BSScript { class IVirtualMachine; }

// FNV Caravan and the casino games: B21_LotW_Minigames natives, the Minigames/<plugin>.json catalog
// BACUP writes (casinos, cards, NPC decks, art), the player's card collection and casino winnings in the co-save, and
// include/B21LegendsMinigamesAPI.h for the UI (Fusion HUD draws the tables).
namespace b21lotw::minigames
{
    // kGameDataReady: reads the catalogs.
    bool Install();
    bool Register(RE::BSScript::IVirtualMachine* vm);
    void Revert();
    void Save(const F4SE::SerializationInterface* serialization);
    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length);
}
