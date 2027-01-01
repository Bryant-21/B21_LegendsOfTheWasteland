#include "pch.h"
#include "SpeechChallenges.h"

#undef ERROR

#include <random>

namespace b21lotw::speech
{
    namespace
    {
        constexpr auto kPlayerLine = "B21_LotW_SpeechChallengeInfo";

        RE::BSTSmartPointer<RE::BSScript::Object> ScriptOn(const RE::TESForm* form, const char* name)
        {
            RE::BSTSmartPointer<RE::BSScript::Object> script;
            const auto* game = RE::GameVM::GetSingleton();
            const auto  vm = game ? game->GetVM() : nullptr;
            if (!vm || !form) return script;
            const auto handle = vm->GetObjectHandlePolicy().GetHandleForObject(static_cast<std::uint32_t>(form->GetFormType()), form);
            if (!vm->FindBoundObject(handle, name, false, script, false)) script.reset();
            return script;
        }

        RE::TESGlobal* Global(const RE::BSScript::Variable* value)
        {
            return value && value->is<RE::BSScript::Object>() ? RE::BSScript::UnpackVariable<RE::TESGlobal>(*value) : nullptr;
        }

        // The speaker's answer is picked when the player's line ends, and its success response asks for the Success global.
        // A script that rolls later than that fails even a chance of 100%.
        void Roll(const RE::TESTopicInfo* line)
        {
            const auto script = ScriptOn(line, kPlayerLine);
            if (!script) return;
            const auto* difficulty = script->GetProperty("Difficulty");
            const auto* owner = script->GetProperty("Challenges");
            if (!difficulty || !difficulty->is<std::int32_t>() || !owner || !owner->is<RE::BSScript::Object>()) return;
            const auto challenges = RE::BSScript::get<RE::BSScript::Object>(*owner);
            if (!challenges) return;
            const auto* list = challenges->GetProperty("Chances");
            const auto  chances = list && list->is<RE::BSScript::Array>() ? RE::BSScript::get<RE::BSScript::Array>(*list) : nullptr;
            const auto  index = static_cast<std::uint32_t>(RE::BSScript::get<std::int32_t>(*difficulty) - 1);
            const auto* chance = chances && index < chances->elements.size() ? Global(&chances->elements[index]) : nullptr;
            auto*       success = Global(challenges->GetProperty("Success"));
            if (!chance || !success) {
                REX::ERROR("speech challenge {:08X} has no chance or no result to set", line->GetFormID());
                return;
            }
            static std::mt19937 random{ std::random_device{}() };
            const auto          percent = static_cast<std::int32_t>(chance->value);
            const auto          rolled = std::uniform_int_distribution<std::int32_t>{ 0, 99 }(random);
            success->value = rolled < percent ? 1.0F : 0.0F;
            REX::INFO("speech challenge {:08X}: {}%, rolled {}, {}", line->GetFormID(), percent, rolled, rolled < percent ? "succeeded" : "failed");
        }

        class LineSink final : public RE::BSTEventSink<RE::TESTopicInfoEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESTopicInfoEvent& event, RE::BSTEventSource<RE::TESTopicInfoEvent>*) override
            {
                if (event.eventType == RE::TESTopicInfoEvent::EventType::kBegin) Roll(RE::TESForm::GetFormByID<RE::TESTopicInfo>(event.topicInfoFormID));
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // Quest texts show the value a global had when the quest started, and since talk quests start with the game, their
        // prompts read 0%. Papyrus can only update a quest it knows (Quest.UpdateCurrentInstanceGlobal), so every quest
        // that shows a chance is brought up to date here.

        void ShowChances(std::monostate, std::vector<RE::TESGlobal*> chances)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) return;
            for (const auto* quest : data->GetFormArray<RE::TESQuest>()) {
                if (!quest) continue;
                for (auto* instance : quest->instanceData) {
                    if (!instance) continue;
                    for (auto& shown : instance->valueData) {
                        if (shown.global && std::ranges::find(chances, shown.global) != chances.end()) shown.value = shown.global->value;
                    }
                }
            }
        }
    }

    bool Register(RE::BSScript::IVirtualMachine* vm)
    {
        vm->BindNativeMethod("B21_LotW_Script", "ShowChances", ShowChances, false, false);
        return true;
    }

    bool Install()
    {
        static LineSink sink;
        auto*           lines = RE::TESTopicInfoEvent::GetEventSource();
        if (!lines) return false;
        lines->RegisterSink(&sink);
        return true;
    }
}
