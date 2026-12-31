#include "pch.h"
#include "ScriptNatives.h"
#include "GameIDs.h"
#include "RecipeMenu.h"

#undef ERROR

#include <mutex>
#include <unordered_set>

// B21_LotW_Script keeps LotW's radio; the other GECK commands are Fusion:Geck's (FusionPapyrus.dll).
// Every native is bound non-tasklet, so the VM runs it on the main thread: engine calls need no task queue.
namespace b21lotw::script
{
    namespace
    {
        constexpr std::uint32_t kSilencedRadioRecord = 'RDOF';
        constexpr std::uint32_t kRecordVersion = 1;

        // Transmitters SetRadioTransmitterActive turned off; FO4 keeps no such state (ExtraAliasInstanceArray::FinishLoadGame
        // registers every aliased transmitter again), so the co-save does.
        std::unordered_set<RE::TESFormID> silencedTransmitters;
        std::mutex silencedTransmittersLock;

        bool ShowRecipeMenu(std::monostate, RE::BGSKeyword* category)
        {
            return recipe_menu::Show(category);
        }

        float GetRadioFrequency(std::monostate, RE::TESObjectREFR* ref)
        {
            const auto* extra = ref && ref->extraList ? ref->extraList->GetByType<RE::ExtraRadioData>() : nullptr;
            return extra ? extra->data.radioStation : 0.0F;
        }

        // GECK SetBroadcastState: a transmitter broadcasts the quests whose alias holds it (BGSRefAlias::ApplyToRef
        // registers it, RemoveFromRef unregisters it), so on/off re-registers or unregisters it for each.
        void ApplyTransmitter(RE::TESObjectREFR* ref, bool on)
        {
            const auto* aliases = ref->extraList ? ref->extraList->GetByType<RE::ExtraAliasInstanceArray>() : nullptr;
            if (!aliases || !ref->extraList->HasType(RE::ExtraRadioData::TYPE)) return;
            static REL::Relocation<void(RE::TESObjectREFR&, std::uint32_t, RE::TESObjectREFR*)> registerTransmitter{ ids::RegisterRadioTransmitter };
            static REL::Relocation<void(RE::TESObjectREFR&, std::uint32_t)> unregisterTransmitter{ ids::UnregisterRadioTransmitter };
            for (const auto& instance : aliases->aliasArray) {
                if (!instance.quest) continue;
                if (on) {
                    registerTransmitter(*ref, instance.quest->GetFormID(), nullptr);
                } else {
                    unregisterTransmitter(*ref, instance.quest->GetFormID());
                }
            }
        }

        void SetRadioTransmitterActive(std::monostate, RE::TESObjectREFR* ref, bool on)
        {
            if (!ref) return;
            ApplyTransmitter(ref, on);
            const std::scoped_lock guard(silencedTransmittersLock);
            if (on) {
                silencedTransmitters.erase(ref->GetFormID());
            } else {
                silencedTransmitters.insert(ref->GetFormID());
            }
        }

        // FO4's GetBroadcastState command is empty; a transmitter broadcasts until SetRadioTransmitterActive silences it.
        bool IsRadioTransmitterActive(std::monostate, RE::TESObjectREFR* ref)
        {
            if (!ref) return false;
            const std::scoped_lock guard(silencedTransmittersLock);
            return !silencedTransmitters.contains(ref->GetFormID());
        }

        // BACUP gives each StartRadioConversation (station, topic) a Radio scene on the station quest playing the topic,
        // or a station copy whose responses share (dataInfo) the topic's; no topic means the BeginOnQuestStart loop. A speaker
        // that is no station has a quest of its own with no loop: its scene answers whatever topic the script names, because
        // the responses may share a per-quest split of that topic.
        RE::BGSScene* GetRadioScene(std::monostate, RE::TESObjectREFR* transmitter, RE::TESTopic* topic)
        {
            constexpr std::uint32_t kBeginOnQuestStart = 1;
            const auto* aliases = transmitter && transmitter->extraList ? transmitter->extraList->GetByType<RE::ExtraAliasInstanceArray>() : nullptr;
            if (!aliases) return nullptr;
            const auto plays = [topic](const RE::TESTopic* played) {
                if (!played || played == topic) return played != nullptr;
                for (std::uint32_t i = 0; i < played->numTopicInfos; ++i) {
                    const auto* info = played->topicInfos[i];
                    if (info && info->dataInfo && info->dataInfo->parentTopic == topic) return true;
                }
                return false;
            };
            RE::BGSScene* speech = nullptr;
            for (const auto& instance : aliases->aliasArray) {
                if (!instance.quest) continue;
                bool hasLoop = false;
                RE::BGSScene* conversation = nullptr;
                for (auto* scene : instance.quest->scenes) {
                    if (!scene) continue;
                    const bool loop = (scene->flags & kBeginOnQuestStart) != 0;
                    hasLoop |= loop;
                    if (loop != !topic) continue;
                    if (!topic) return scene;
                    for (auto* action : scene->actions) {
                        if (!action || action->GetActionType() != RE::SCENE_ACTION_TYPE::kRadio) continue;
                        if (plays(static_cast<RE::BGSSceneActionRadio*>(action)->topic)) return scene;
                        if (!conversation) conversation = scene;
                    }
                }
                if (topic && !hasLoop && !speech) speech = conversation;
            }
            return speech;
        }

        // Older conversions end New Vegas' credits by closing the game, where New Vegas shows its main menu.
        void QuitGame(RE::BSScript::IVirtualMachine& vm, std::uint32_t stackID, std::monostate)
        {
            RE::BSTSmartPointer<RE::BSScript::Stack> stack;
            if (static_cast<RE::BSScript::Internal::VirtualMachine&>(vm).GetStackByID(stackID, stack) && stack) {
                for (const auto* frame = stack->top; frame; frame = frame->previousFrame) {
                    if (const auto& function = frame->owningFunction; function && _strnicmp(function->GetObjectTypeName().c_str(), "FNV_S_", 6) == 0) {
                        const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)> noArguments{ [](auto&) { return true; } };
                        vm.DispatchStaticCall("Game", "QuitToMainMenu", noArguments, RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>{});
                        return;
                    }
                }
            }
            if (auto* main = RE::Main::GetSingleton()) main->quitGame = true;
        }
    }

    void PostLoad()
    {
        const std::scoped_lock guard(silencedTransmittersLock);
        for (const auto id : silencedTransmitters) {
            if (auto* ref = RE::TESForm::GetFormByID<RE::TESObjectREFR>(id)) ApplyTransmitter(ref, false);
        }
    }

    bool Register(RE::BSScript::IVirtualMachine* vm)
    {
        constexpr auto script = "B21_LotW_Script";
        vm->BindNativeMethod(script, "IsRadioTransmitterActive", IsRadioTransmitterActive, false, false);
        vm->BindNativeMethod(script, "GetRadioFrequency", GetRadioFrequency, false, false);
        vm->BindNativeMethod(script, "SetRadioTransmitterActive", SetRadioTransmitterActive, false, false);
        vm->BindNativeMethod(script, "GetRadioScene", GetRadioScene, false, false);
        vm->BindNativeMethod(script, "ShowRecipeMenu", ShowRecipeMenu, false, false);
        vm->BindNativeMethod("Debug", "QuitGame", QuitGame, false, false);
        return true;
    }

    void Revert()
    {
        const std::scoped_lock guard(silencedTransmittersLock);
        silencedTransmitters.clear();
    }

    void Save(const F4SE::SerializationInterface* serialization)
    {
        const std::scoped_lock guard(silencedTransmittersLock);
        const std::vector<RE::TESFormID> silenced(silencedTransmitters.begin(), silencedTransmitters.end());
        if (!silenced.empty() && !serialization->WriteRecord(kSilencedRadioRecord, kRecordVersion, silenced.data(),
                static_cast<std::uint32_t>(silenced.size() * sizeof(RE::TESFormID)))) {
            REX::ERROR("script: silenced radio co-save write failed");
        }
    }

    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length)
    {
        if (type != kSilencedRadioRecord) return false;
        if (version != kRecordVersion || length % sizeof(RE::TESFormID) != 0) {
            REX::ERROR("script: silenced radio record v{} ({} bytes) unreadable", version, length);
            return true;
        }
        std::vector<RE::TESFormID> saved(length / sizeof(RE::TESFormID));
        if (serialization->ReadRecordData(saved.data(), length) != length) return true;
        const std::scoped_lock guard(silencedTransmittersLock);
        for (const auto id : saved) {
            if (const auto resolved = serialization->ResolveFormID(id)) silencedTransmitters.insert(*resolved);
        }
        return true;
    }
}
