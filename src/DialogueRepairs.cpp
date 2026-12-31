#include "pch.h"
#include "DialogueRepairs.h"
#include "fusionframework/FormLookup.h"
#include "fusionframework/Task.h"

namespace b21lotw::dialogue_repairs
{
    constexpr auto kPlugin = "FNV.esm";

    // Conversions up to BACUP 1.0.4 left out every New Vegas answer that several questions share. These people take a yes
    // only in the list of their first talk then: whoever left it was asked "you think about my offer?" with no way to
    // accept. The silent line that resumes that list trades places and conditions with the question and says it, so the
    // question opens a list with a yes. A newer conversion has other lists, whose lines have other ids.
    struct RefusedOffer
    {
        std::uint32_t question;
        std::uint32_t greeting;
        std::uint32_t firstList;
        const char*   who;
    };

    constexpr RefusedOffer kRefusedOffers[]{
        { 0x11A296, 0xFF677F, 0xFC8E8D, "The King" },
        { 0x0F0A56, 0xFFBB49, 0xFC9FAF, "Thomas Hildern" },
        { 0x13E462, 0xFFA0D9, 0xFC9923, "Andy Scabb" },
        { 0x12588A, 0xFF771D, 0xFC921B, "Jean-Baptiste Cutting" },
        { 0x125E57, 0xFF433C, 0xFC87DF, "Dead Sea" },
    };

    void OfferAgain()
    {
        using fusionframework::forms::LookupForm;
        for (const auto& offer : kRefusedOffers) {
            auto* question = LookupForm<RE::TESTopicInfo>(offer.question, kPlugin);
            auto* greeting = LookupForm<RE::TESTopicInfo>(offer.greeting, kPlugin);
            auto* list = LookupForm<RE::TESTopicInfo>(offer.firstList, kPlugin);
            auto* topic = greeting ? greeting->parentTopic : nullptr;
            if (!question || !list || !topic || greeting->dataInfo != question || list->dataInfo || list->parentTopic != topic) continue;
            const std::span lines(topic->topicInfos, topic->numTopicInfos);
            const auto      greetingAt = std::ranges::find(lines, greeting);
            const auto      listAt = std::ranges::find(lines, list);
            if (greetingAt == lines.end() || listAt == lines.end()) continue;
            std::iter_swap(greetingAt, listAt);
            std::swap(greeting->infoIndex, list->infoIndex);
            std::swap(greeting->objConditions.head, list->objConditions.head);
            list->dataInfo = question;
            REX::INFO("{} can be told yes again: line {:08X}", offer.who, list->GetFormID());
        }
    }

    // Sunny Smiles answers "Everything all right?", whose menu offers no lesson, whenever Back in the Saddle runs and none of
    // its steps is due. The quest runs from the moment the Courier leaves Doc Mitchell's house, so nobody could ask her for
    // the lesson. That greeting now waits for the lesson to start.
    void OfferSunnysLesson()
    {
        constexpr std::uint16_t kLessonStarted = 10;
        const auto*           saddle = fusionframework::forms::LookupForm<RE::TESQuest>(0x10A214, kPlugin);
        for (const std::uint32_t id : { 0xFEBE5Au, 0xFEBE5Bu }) {
            const auto* line = saddle ? fusionframework::forms::LookupForm<RE::TESTopicInfo>(id, kPlugin) : nullptr;
            auto*       running = line ? line->objConditions.head : nullptr;
            if (!running || running->data.functionData.function != RE::SCRIPT_OUTPUT::kScript_GetQuestRunning ||
                running->data.functionData.param[0] != saddle) continue;
            running->data.functionData.function = RE::SCRIPT_OUTPUT::kScript_GetStageDone;
            running->data.functionData.param[1] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(kLessonStarted));
            REX::INFO("Sunny Smiles offers her lesson: line {:08X}", line->GetFormID());
        }
    }

    // Handing Mr. House the Platinum Chip after a threat leaves three answers, all shared ones, and each sends the Courier to
    // the basement. Without them he only repeats "To the elevator" and The House Always Wins stands still. His reminders
    // now say the line that tells the way and starts that part, also in saves already stuck.
    void SendToTheBasement()
    {
        using fusionframework::forms::LookupForm;
        auto* way = LookupForm<RE::TESTopicInfo>(0x120F08, kPlugin);
        if (!way) return;
        for (const std::uint32_t id : { 0xFE91B6u, 0xFE91B7u, 0xFE91B8u, 0xFE91B9u }) {
            auto* reminder = LookupForm<RE::TESTopicInfo>(id, kPlugin);
            if (!reminder || !reminder->dataInfo) continue;
            if (reminder->dataInfo != LookupForm<RE::TESTopicInfo>(0x120F27, kPlugin) && reminder->dataInfo != LookupForm<RE::TESTopicInfo>(0x1599CA, kPlugin)) continue;
            reminder->dataInfo = way;
            REX::INFO("Mr. House sends the Courier to the basement: line {:08X}", reminder->GetFormID());
        }
    }

    // Conversions up to BACUP 1.0.4 count Red's greeting back in Big Town as said once she got one of several answers in her
    // cell. She never asked for help against the next attack then, and Big Trouble in Big Town could not go on. It now
    // waits for the quest instead, also in saves already stuck.
    void WelcomeRedHome()
    {
        constexpr auto          kFallout3 = "FO3.esm";
        constexpr std::uint16_t kAttackAhead = 50;
        auto*       bigTrouble = fusionframework::forms::LookupForm<RE::TESQuest>(0x014E94, kFallout3);
        const auto* greeting = fusionframework::forms::LookupForm<RE::TESTopicInfo>(0x02AB6F, kFallout3);
        if (!bigTrouble || !greeting) return;
        for (const std::uint32_t id : { 0xFF8171u, 0xFF8172u }) {
            const auto* line = fusionframework::forms::LookupForm<RE::TESTopicInfo>(id, kFallout3);
            if (!line || line->dataInfo != greeting) continue;
            for (auto* item = line->objConditions.head; item; item = item->next) {
                if (item->data.functionData.function != RE::SCRIPT_OUTPUT::kScript_GetStageDone) continue;
                item->data.functionData.param[0] = bigTrouble;
                item->data.functionData.param[1] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(kAttackAhead));
                REX::INFO("Red asks for help back in Big Town: line {:08X}", line->GetFormID());
            }
        }
    }

    // The panel in Hoover Dam's control room that takes the override chip has no name, and Fallout 4 offers no E on a thing
    // without one: the battle stood still there for Mr. House and for Yes Man.
    void NameTheDamPanel()
    {
        auto* panel = fusionframework::forms::LookupForm<RE::BGSTalkingActivator>(0x15423A, kPlugin);
        if (!panel || panel->GetFullNameLength()) return;
        panel->fullName = "Control Panel";
        REX::INFO("Hoover Dam's control panel {:08X} can be used", panel->GetFormID());
    }

    // Mr. House or Yes Man speaks through that panel once the chip is in, and what he says unlocks the east power plant.
    // Their lines ask for a speaker who is one of them, and Fallout 4 asks the panel itself. A newer conversion asks the
    // panel who it speaks for, and they greet the Courier there without this.
    using Clock = std::chrono::steady_clock;
    Clock::time_point panelSpoke{};
    bool              yesManAsks{};
    bool              questionOpen{};

    bool SpeaksForPanel(RE::TESTopicInfo* line, RE::Actor* actor)
    {
        bool repaired = false;
        for (auto* item = line ? line->objConditions.head : nullptr; item; item = item->next) {
            auto& test = item->data.functionData;
            if (test.function != RE::SCRIPT_OUTPUT::kScript_GetIsID) continue;
            test.function = RE::SCRIPT_OUTPUT::kScript_IsTalkingActivatorActor;
            test.param[0] = actor;
            repaired = true;
        }
        return repaired;
    }

    // The panel, once the chip is in and as long as nothing said there moved the battle on.
    RE::TESObjectREFR* PanelWithChip(std::uint32_t battleId)
    {
        using fusionframework::forms::LookupForm;
        constexpr std::uint16_t kInstallTheChip = 10;
        const auto* battle = LookupForm<RE::TESQuest>(battleId, kPlugin);
        if (!battle || battle->currentStage != kInstallTheChip) return nullptr;
        auto*       panel = LookupForm<RE::TESObjectREFR>(0x153FCE, kPlugin);
        const auto* game = RE::GameVM::GetSingleton();
        const auto  vm = game ? game->GetVM() : nullptr;
        if (!vm || !panel || !panel->Get3D()) return nullptr;
        const auto handle = vm->GetObjectHandlePolicy().GetHandleForObject(static_cast<std::uint32_t>(panel->GetFormType()), panel);
        RE::BSTSmartPointer<RE::BSScript::Object> script;
        if (!vm->FindBoundObject(handle, "FNV_S_1554E1", false, script, false) || !script) return nullptr;
        const auto* installed = script->GetProperty("bDoOnce");
        return installed && installed->is<std::int32_t>() && RE::BSScript::get<std::int32_t>(*installed) == 1 ? panel : nullptr;
    }

    void SayThroughPanel(RE::TESObjectREFR* panel, const RE::TESTopicInfo* line)
    {
        const auto* game = RE::GameVM::GetSingleton();
        const auto  vm = game ? game->GetVM() : nullptr;
        if (!vm || !line || !line->parentTopic) return;
        panelSpoke = Clock::now();
        const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)> arguments{ [panel, topic = line->parentTopic](auto& out) {
            RE::BSScrapArray<RE::BSScript::Variable> values{ 3u };
            RE::BSScript::PackVariable(values[0], panel);
            RE::BSScript::PackVariable(values[1], topic);
            RE::BSScript::PackVariable(values[2], static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()));
            out = std::move(values);
            return true;
        } };
        vm->DispatchStaticCall("Fusion:Geck", "SayToActor", arguments, RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>{});
        REX::INFO("Hoover Dam's control panel speaks: topic {:08X}", line->parentTopic->GetFormID());
    }

    constexpr std::uint32_t kIndependentBattle = 0x154233, kBlowTheGenerators = 0x179154, kPowerTheFort = 0x179155;

    class YesManAnswer final : public RE::IMessageBoxCallback
    {
    public:
        void operator()(std::uint8_t button) override
        {
            F4SE::GetTaskInterface()->AddTask([line = button ? kBlowTheGenerators : kPowerTheFort] {
                questionOpen = false;
                if (auto* panel = PanelWithChip(kIndependentBattle)) SayThroughPanel(panel, fusionframework::forms::LookupForm<RE::TESTopicInfo>(line, kPlugin));
            });
        }
    };

    void SpeakAtTheDam()
    {
        using fusionframework::forms::LookupForm;
        // The longest speech, Mr. House's, takes 50 seconds, and the stage follows its last sentence.
        constexpr auto kSpeech = std::chrono::seconds(90);
        constexpr auto kQuestion = std::chrono::seconds(25);
        static bool houseSilent = false, yesManSilent = false;
        if (questionOpen) return;
        const auto since = Clock::now() - panelSpoke;
        if (yesManAsks && since >= kQuestion) {
            yesManAsks = false;
            auto* boxes = RE::MessageMenuManager::GetSingleton();
            if (!boxes || !PanelWithChip(kIndependentBattle)) return;
            questionOpen = true;
            boxes->Create("", "Yes Man waits for your answer.", new YesManAnswer, RE::WARNING_TYPES::kInGameMessage, "Send power to the Fort.",
                "I want this dam out of operation.");
            return;
        }
        if (since < kSpeech) return;
        if (auto* panel = PanelWithChip(0x154234)) {
            auto* line = LookupForm<RE::TESTopicInfo>(0x1554D8, kPlugin);
            houseSilent |= SpeaksForPanel(line, LookupForm<RE::Actor>(0x1264C5, kPlugin));
            if (houseSilent) SayThroughPanel(panel, line);
        } else if (panel = PanelWithChip(kIndependentBattle)) {
            auto* asks = LookupForm<RE::TESTopicInfo>(0x1554D6, kPlugin);
            auto* noArmy = LookupForm<RE::TESTopicInfo>(0x15E496, kPlugin);
            for (auto* line : { asks, noArmy, LookupForm<RE::TESTopicInfo>(kBlowTheGenerators, kPlugin), LookupForm<RE::TESTopicInfo>(kPowerTheFort, kPlugin) })
                yesManSilent |= SpeaksForPanel(line, LookupForm<RE::Actor>(0x1164FA, kPlugin));
            if (!yesManSilent) return;
            // Without the Fort's Securitrons he asks nothing and has the generators blown.
            const auto* army = LookupForm<RE::TESGlobal>(0x132F3C, kPlugin);
            yesManAsks = army && army->value == 1.0F;
            SayThroughPanel(panel, asks);
        }
    }

    // Each of these answers was a shared one: "The Boomers have already vowed to help me out", "I pretty much wiped them out" and
    // "Tell me again what you want me to do?". Whoever saw to the Boomers before Mr. House asked, or left his talk about the
    // president once, had nothing to tell him. Without lines of their own, the topics tell an older conversion.
    bool LostAnswer(std::uint32_t topic)
    {
        const auto* answer = fusionframework::forms::LookupForm<RE::TESTopic>(topic, kPlugin);
        return answer && answer->numTopicInfos == 0;
    }

    void AskAboutThePresidentAgain()
    {
        if (!LostAnswer(0x14F540)) return;
        // Behind this question come the lines that explain the job and take a yes.
        for (const std::uint32_t id : { 0xFE918Eu, 0xFE918Fu }) {
            auto* question = fusionframework::forms::LookupForm<RE::TESTopicInfo>(id, kPlugin);
            if (!question || !question->dataInfo || question->dataInfo != fusionframework::forms::LookupForm<RE::TESTopicInfo>(0x14F56A, kPlugin) || !question->objConditions.head) continue;
            question->objConditions.head->data.value = -1.0f;
            REX::INFO("Mr. House explains the president's visit again: line {:08X}", question->GetFormID());
        }
    }

    void HearAboutTheBoomers()
    {
        using fusionframework::forms::LookupForm;
        static const bool lost = LostAnswer(0x141883);
        const auto*       boomers = lost ? LookupForm<RE::TESGlobal>(0x132F38, kPlugin) : nullptr;
        if (!boomers) return;
        const auto* told = boomers->value == 1.0f ? LookupForm<RE::TESTopicInfo>(0x14188F, kPlugin) :
                           boomers->value == 2.0f ? LookupForm<RE::TESTopicInfo>(0x14189F, kPlugin) : nullptr;
        for (const auto [first, own] : { std::pair{ 0xFE91A4u, 0x1418C1u }, std::pair{ 0xFE91A2u, 0x14F567u } }) {
            for (const std::uint32_t id : { first, first + 1 }) {
                auto* request = LookupForm<RE::TESTopicInfo>(id, kPlugin);
                auto* line = told ? told : LookupForm<RE::TESTopicInfo>(own, kPlugin);
                if (request && request->dataInfo && line) request->dataInfo = const_cast<RE::TESTopicInfo*>(line);
            }
        }
    }

    // The two Securitrons that show their new weapons in the Lucky 38's basement hit themselves with the grenades: Fallout 4
    // throws those shorter than the targets need. A death there fails every quest for Mr. House, so they take no harm meanwhile.
    bool guarded = false;

    void GuardDemonstration()
    {
        using fusionframework::forms::LookupForm;
        const auto shown = [](std::uint32_t quest, std::uint16_t objective) {
            const auto* form = LookupForm<RE::TESQuest>(quest, kPlugin);
            return form && std::ranges::any_of(form->objectives, [objective](const RE::BGSQuestObjective* entry) {
                return entry && entry->index == objective && entry->state == std::to_underlying(RE::QUEST_OBJECTIVE_STATE::kDisplayed);
            });
        };
        const bool guard = shown(0x147885, 26) || shown(0x157321, 34);
        if (guard == guarded) return;
        const auto* game = RE::GameVM::GetSingleton();
        const auto vm = game ? game->GetVM() : nullptr;
        if (!vm) return;
        guarded = guard;
        for (const std::uint32_t id : { 0x122C1Eu, 0x15B8C4u }) {
            auto* robot = LookupForm<RE::Actor>(id, kPlugin);
            if (!robot) continue;
            const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)> ghost{ [guard](auto& out) {
                RE::BSScrapArray<RE::BSScript::Variable> values{ 1u };
                values[0] = guard;
                out = std::move(values);
                return true;
            } };
            const auto handle = vm->GetObjectHandlePolicy().GetHandleForObject(static_cast<std::uint32_t>(robot->GetFormType()), robot);
            vm->DispatchMethodCall(handle, RE::BSFixedString("Actor"), "SetGhost", ghost, RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>{});
        }
        REX::INFO("the Securitrons of the Lucky 38's demonstration {}", guard ? "take no harm" : "can be harmed again");
    }

    // Up to Fusion Papyrus 4.0 Victor dropped his "Where to?" at the Lucky 38's lifts, and his script still waits for its
    // end in every save where he was asked once. It took no more questions, and showed the floors over the next talk.
    void LoadedGame()
    {
        guarded = false;
        panelSpoke = {};
        yesManAsks = questionOpen = false;
        const auto* game = RE::GameVM::GetSingleton();
        const auto vm = game ? game->GetVM() : nullptr;
        if (!vm || !fusionframework::forms::LoadedFile(kPlugin)) return;
        for (const std::uint32_t id : { 0x15725Fu, 0x157260u, 0x157261u, 0x157262u }) {
            auto* victor = fusionframework::forms::LookupForm<RE::Actor>(id, kPlugin);
            if (!victor) continue;
            const auto handle = vm->GetObjectHandlePolicy().GetHandleForObject(static_cast<std::uint32_t>(victor->GetFormType()), victor);
            RE::BSTSmartPointer<RE::BSScript::Object> script;
            if (!vm->FindBoundObject(handle, "FNV_S_15725D", false, script, false) || !script) continue;
            auto* counter = script->GetProperty("DelayCounter");
            if (!counter || !counter->is<std::int32_t>() || RE::BSScript::get<std::int32_t>(*counter) != 1) continue;
            *counter = std::int32_t{ 0 };
            REX::INFO("Victor {:08X} can be asked for a floor again", victor->GetFormID());
        }
    }

    void Apply()
    {
        OfferSunnysLesson();
        OfferAgain();
        SendToTheBasement();
        WelcomeRedHome();
        AskAboutThePresidentAgain();
        NameTheDamPanel();
        if (fusionframework::forms::LoadedFile(kPlugin)) fusionframework::task::Every(std::chrono::seconds(1), [] { return true; }, [] { GuardDemonstration(); HearAboutTheBoomers(); SpeakAtTheDam(); });
    }
}
