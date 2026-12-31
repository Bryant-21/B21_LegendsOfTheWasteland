#pragma once

namespace F4SE { class SerializationInterface; }
namespace RE::BSScript { class IVirtualMachine; }

namespace b21lotw::skills
{
    // Finds the converted skill actor values, perks and the LegacySkills catalog; registers the level-up, book and
    // weapon-damage handlers (kGameDataReady, before actor_updates::Install).
    bool Install();
    // FO4's perk chart lists every playable, non-hidden perk in the load order and files it by its actor value
    // condition: a converted perk gated on a skill >= 60 makes grid row 60, and the chart's ActionScript stops on the
    // empty rows before it shows anything. Hides the playable perks of FNV.esm, FO3.esm and every plugin mastering them
    // (kGameDataReady, with skills off too). BACUP writes them hidden, but conversions up to 1.0.4 missed Chemist.
    void HideConvertedPerks();
    bool Register(RE::BSScript::IVirtualMachine* vm);
    // New game: picks the ruleset from the alternate start and asks for tag skills.
    void NewGame();
    // After a load or a new game: rewrites every skill's base value from SPECIAL, tags and spent points.
    void AdoptUnsetSave();
    void Refresh();
    // The current character plays by an FNV/FO3 ruleset (lock-free read: the HasPerk condition asks from any thread).
    bool LegacyCharacter();
    // The player's current value of a skill slot (SkillRules.h Slot), 0 without the skill.
    float PlayerSkill(std::size_t slot);
    // The converted skill actor value of a slot (null without the skill).
    RE::ActorValueInfo* SkillValueInfo(std::size_t slot);
    // The skill slot a weapon uses (SkillRules.h Slot), if it is a converted weapon.
    std::optional<std::uint8_t> WeaponSkill(const RE::TESForm* weapon);
    // GECK IsPlayerTagSkill / SetPlayerTagSkill on a converted skill actor value (false / no-op for any other).
    bool IsTagged(const RE::ActorValueInfo* skill);
    void SetTagged(const RE::ActorValueInfo* skill, bool tagged);
    void Revert();
    void Save(const F4SE::SerializationInterface* serialization);
    // True when the record was the skill state's.
    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length);
}
