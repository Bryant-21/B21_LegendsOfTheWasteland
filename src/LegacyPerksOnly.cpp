#include "pch.h"
#include "LegacyPerksOnly.h"
#include "Catalog.h"
#include "LegacyPerksOnlyRules.h"
#include "Skills.h"

#include "fusionframework/PerkGates.h"
#include "fusionframework/PerkSystem.h"

namespace b21lotw::legacyperks
{
    namespace
    {
        using namespace b21lotw::skills;
        namespace perksystem = fusionframework::perksystem;

        constexpr const char* kSystem = "legends";

        // Built at Install and read-only afterwards: the framework asks from any thread.
        fusionframework::perkgates::Table table;

        RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }

        bool Satisfies(const RE::BGSPerk& perk)
        {
            auto* player = Player();
            if (!player) return false;
            const auto mode = perksystem::ModeOf(kSystem);
            if (mode == perksystem::Mode::kFo4) return table.Owned(&perk, *player);
            return mode == perksystem::Mode::kOwn && table.Opens(&perk, *player);
        }

        bool Belongs() { return LegacyCharacter(); }
    }

    void Install()
    {
        for (const auto& row : kFo4Gates) {
            fusionframework::perkgates::Gate gate{ .grant = row.grant };
            for (auto key : row.ranks)
                if (!key.empty()) gate.ranks.push_back(catalog::Lookup<RE::BGSPerk>(key));
            if (std::ranges::count(gate.ranks, nullptr) != 0) {
                // Every rank of a chain is in Fallout4.esm or a DLC master; a missing DLC leaves that chain out.
                REX::INFO("perk system: {} not fully loaded; left out", row.name);
                continue;
            }
            if (row.skill != kNoSkill) gate.skills.push_back(SkillValueInfo(row.skill));
            for (auto key : row.perks)
                if (auto* perk = key.empty() ? nullptr : catalog::Lookup<RE::BGSPerk>(key)) gate.perks.push_back(perk);
            table.Add(std::move(gate));
        }
        for (auto key : kRuntimeGranted)
            if (auto* perk = catalog::Lookup<RE::BGSPerk>(key)) perksystem::Keep(perk);
        constexpr auto modes = static_cast<std::uint8_t>(perksystem::Bit(perksystem::Mode::kOwn) | perksystem::Bit(perksystem::Mode::kBeside) |
                                                         perksystem::Bit(perksystem::Mode::kFo4));
        if (!perksystem::Register({ kSystem, "Legends of the Wasteland (FNV/FO3 skills and perks)", modes, perksystem::Mode::kBeside, Belongs,
                                    Satisfies }))
            REX::ERROR("perk system: Legends registration refused");
        REX::INFO("perk system: Legends mode {}, {} FO4 perk chains mapped", static_cast<int>(perksystem::ModeOf(kSystem)), table.Size());
    }

    void Update()
    {
        auto* player = Player();
        if (!player || perksystem::ModeOf(kSystem) != perksystem::Mode::kOwn) return;
        perksystem::SetGrants(kSystem, table.Grants(*player));
    }

    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t)
    {
        if (type != 'LPOB') return false;
        const auto read = [&](auto& value) { return serialization->ReadRecordData(&value, sizeof(value)) == sizeof(value); };
        const auto resolve = [&](std::uint32_t saved) {
            const auto id = serialization->ResolveFormID(saved);
            auto* form = id ? RE::TESForm::GetFormByID(*id) : nullptr;
            return form ? form->As<RE::BGSPerk>() : nullptr;
        };
        std::int32_t points{};
        std::uint32_t count{}, granted{};
        std::vector<std::pair<RE::BGSPerk*, std::uint8_t>> perks;
        std::vector<RE::BGSPerk*> grants;
        bool ok = version == 1 && read(points) && read(count);
        for (std::uint32_t i = 0; ok && i < count; ++i) {
            std::uint32_t id{};
            std::uint8_t rank{};
            ok = read(id) && read(rank);
            if (auto* perk = ok ? resolve(id) : nullptr) perks.emplace_back(perk, rank);
        }
        ok = ok && read(granted);
        for (std::uint32_t i = 0; ok && i < granted; ++i) {
            std::uint32_t id{};
            ok = read(id);
            if (auto* perk = ok ? resolve(id) : nullptr) grants.push_back(perk);
        }
        if (!ok) return true;
        // Before the framework's own pass on this frame's PostLoadGame: back to the player, then the framework sets aside.
        if (const auto* tasks = F4SE::GetTaskInterface()) tasks->AddTask([perks, grants, points] {
            auto* player = Player();
            if (!player) return;
            for (auto* perk : grants) player->RemovePerk(perk);
            for (const auto& [perk, rank] : perks)
                if (player->GetPerkRank(perk) == 0) player->AddPerk(perk, rank);
            player->perkCount = static_cast<std::int8_t>(std::clamp<std::int32_t>(player->perkCount + points, 0, 127));
            REX::INFO("perk system: {} FO4 perks and {} points from Legends' old record given back", perks.size(), points);
            perksystem::Refresh();
        });
        return true;
    }
}
