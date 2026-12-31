#include "pch.h"
#include "GameIDs.h"
#include "QuestObjectives.h"
#include "fusionframework/Hooks.h"

#include <utility>

namespace b21lotw::quest_objectives
{
    namespace
    {
        using SetState = void (*)(RE::BGSQuestObjective*, RE::QUEST_OBJECTIVE_STATE);
        SetState originalSetState{};

        // New Vegas and Fallout 3 begin many quests by showing an objective, and count them as running from then on. Fallout 4
        // drops the objective of a quest that was not started, without a word.
        void ShowObjective(RE::BGSQuestObjective* objective, RE::QUEST_OBJECTIVE_STATE state)
        {
            auto* quest = objective->ownerQuest;
            if (state == RE::QUEST_OBJECTIVE_STATE::kDisplayed && quest && !quest->alreadyRun) {
                constexpr std::uint16_t kStarted = 0x81;
                const auto*             file = quest->GetFile(0);
                if ((quest->data.flags & kStarted) == 0 && file && (_stricmp(file->filename, "FNV.esm") == 0 || _stricmp(file->filename, "FO3.esm") == 0)) {
                    using EnsureQuestStarted = bool (*)(RE::TESQuest*, bool&, bool);
                    static REL::Relocation<EnsureQuestStarted> start{ ids::EnsureQuestStarted };
                    bool       delayed = false;
                    const bool started = start(quest, delayed, true);
                    REX::INFO("quest {:08X} {} with its objective {}", quest->GetFormID(), started ? "starts" : "could not start", objective->index);
                }
            }
            originalSetState(objective, state);
        }
    }

    bool Install()
    {
        return fusionframework::hooks::Install({ ids::ObjectiveSetState, reinterpret_cast<void*>(&ShowObjective),
            reinterpret_cast<void**>(&originalSetState) }, "quest objectives");
    }
}
