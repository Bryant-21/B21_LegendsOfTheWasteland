#include "pch.h"
#include "FactionReciprocity.h"
#include "Catalog.h"
#include "FactionReciprocityRules.h"
#include "GameIDs.h"

namespace b21lotw::faction_reciprocity
{
    namespace
    {
        RE::GROUP_REACTION* FindReaction(RE::TESFaction& faction, const RE::TESForm* target)
        {
            for (auto* entry : faction.reactionList) {
                if (entry && entry->form == target) return entry;
            }
            return nullptr;
        }

        bool SameFile(const RE::TESFile* a, const RE::TESFile* b)
        {
            return a && b && _stricmp(a->filename, b->filename) == 0;
        }

        // Every conversion ships this catalog, which keeps vanilla's and other mods' deliberate one-way relations intact.
        const std::vector<const RE::TESFile*>& ConvertedPlugins()
        {
            static const auto plugins = [] {
                std::vector<const RE::TESFile*> files;
                for (const auto& document : catalog::Load("LegacyStats")) files.push_back(catalog::LoadedFile(document.owner));
                return files;
            }();
            return plugins;
        }
    }

    void Apply()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return;
        // The component setter: TESFaction::SetFactionFightReaction also flags the faction changed, writing its list into every save.
        const REL::Relocation<void (*)(RE::TESReactionForm*, RE::TESForm*, std::int32_t)> setFightReaction{ ids::ReactionFormSetFightReaction };
        std::uint32_t added = 0;
        std::uint32_t keptHostile = 0;
        for (auto* source : data->GetFormArray<RE::TESFaction>()) {
            const auto* sourceFile = source ? source->GetFile(0) : nullptr;
            if (!sourceFile || std::ranges::none_of(ConvertedPlugins(), [&](const auto* file) { return SameFile(file, sourceFile); })) continue;
            for (auto* relation : source->reactionList) {
                auto* target = relation && relation->form ? relation->form->As<RE::TESFaction>() : nullptr;
                if (!target) continue;
                const auto reaction = std::to_underlying(relation->fightReaction);
                const auto* reverse = FindReaction(*target, source);
                const bool samePlugin = SameFile(sourceFile, target->GetFile(0));
                if (NeedsReciprocal(reaction, samePlugin, reverse != nullptr)) {
                    setFightReaction(target, source, reaction);
                    ++added;
                } else if (!samePlugin && reverse && IsFriendly(reaction) && !IsFriendly(std::to_underlying(reverse->fightReaction))) {
                    ++keptHostile;
                }
            }
        }
        REX::INFO("faction reciprocity: added {} Friend/Ally reverse reactions, kept {} authored non-friendly ones", added, keptHostile);
    }
}
