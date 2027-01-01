#include "pch.h"
#include "ActorUpdates.h"
#include "AlternateStart.h"
#include "ArmorRatings.h"
#include "ConversionCreature.h"
#include "CreatureWeapons.h"
#include "DialogueRepairs.h"
#include "FactionReciprocity.h"
#include "FnvActorStats.h"
#include "FnvImageSpace.h"
#include "FnvRadiation.h"
#include "FollowPackages.h"
#include "GameModeClock.h"
#include "GoreDebris.h"
#include "LegacyWeaponAmmo.h"
#include "Minigames.h"
#include "PerkFeatures.h"
#include "PersonXp.h"
#include "QuestObjectives.h"
#include "PropertySequences.h"
#include "RecipeMenu.h"
#include "RecordText.h"
#include "RoomFog.h"
#include "ScriptNatives.h"
#include "SettingsPage.h"
#include "Skills.h"
#include "SpeechChallenges.h"
#include "SurvivalFood.h"
#include "UiText.h"

#include "fusionframework/Api.h"
#include "fusionframework/FormLookup.h"
#include "fusionframework/Log.h"
#include "fusionframework/Require.h"
#include "fusionframework/Translations.h"
#include "fusionframework/contracts/B21CND.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>
#undef ERROR

namespace
{
    constexpr auto kName = "B21_LegendsOfTheWasteland";

    bool Enabled(const char* key)
    {
        static const auto config = b21lotw::settings::Store().LoadShared();
        return config->GetBool("Features", key, true);
    }

    void ResetGameState()
    {
        b21lotw::fnv_radiation::Reset();
        b21lotw::clock::ResetRequests();
        b21lotw::fnv_imagespace::Reset();
    }

    void InstallFeatures()
    {
        // The game-mode clock backs the Papyrus natives, so it is not optional.
        if (!b21lotw::quest_objectives::Install()) REX::ERROR("quest objectives unavailable; quests that begin with an objective do not show");
        if (!b21lotw::clock::Install()) REX::ERROR("GameMode clock unavailable; converted GameMode scripts will not tick");
        if (!b21lotw::speech::Install()) REX::ERROR("dialogue events unavailable; FO3 speech challenges are not rolled");
        if (Enabled("bLegacyStats") && !b21lotw::fnv_stats::LoadCatalogs()) REX::ERROR("legacy actor stats unavailable");
        if (Enabled("bFnvRadiation") && !b21lotw::fnv_radiation::Install()) REX::ERROR("FNV radiation unavailable");
        if (Enabled("bFnvImageSpace") && !b21lotw::fnv_imagespace::Install()) REX::ERROR("FNV image-space luminance unavailable");
        if (Enabled("bSkills") && !b21lotw::skills::Install()) REX::ERROR("FNV/FO3 skills and perks unavailable");
        b21lotw::skills::HideConvertedPerks();
        if (Enabled("bSkills") && !b21lotw::perk_features::Install()) REX::ERROR("Quick Draw or Enhanced Sensors unavailable");
        if (Enabled("bMinigames") && !b21lotw::minigames::Install()) REX::ERROR("FNV Caravan and casino games unavailable");
        if (Enabled("bLegacyWeaponAmmo") && !b21lotw::legacy_weapon_ammo::Install()) REX::ERROR("FNV multi-unit ammunition unavailable");
        if (Enabled("bRecipeMenu") && !b21lotw::recipe_menu::Install()) REX::ERROR("FNV recipe menu unavailable");
        // Before property sequences: its movement profiles register the graph clip observer.
        if (Enabled("bCreatureWeapons") && !b21lotw::weapons::Install()) REX::ERROR("creature weapon selection unavailable");
        if (Enabled("bPropertySequences") && !b21lotw::property_sequences::Install()) REX::ERROR("creature property sequences unavailable");
        // Last: installs only the hooks that the features above registered for.
        if (!b21lotw::actor_updates::Install()) REX::ERROR("actor update hooks unavailable; radiation, creature aim and legacy stats inactive");
    }

    // FNV's Weapon Repair Kit (a MISC item since the converter retypes it) counts as a B21_CND basic repair kit.
    void RegisterRepairKit()
    {
        const auto* cnd = fusionframework::api::Find<B21CND_Api>(kB21CNDApi);
        auto* kit = fusionframework::forms::LookupForm<RE::TESObjectMISC>(0x140A68, "FNV.esm");
        if (cnd && FUSIONFRAMEWORK_API_HAS(cnd, addRepairKit) && kit) cnd->addRepairKit(kit, false);
    }

    // Fusion:Geck.IsPlayerTagSkill / SetPlayerTagSkill (FusionPapyrus.dll, optional) read these skills' tags.
    void ProvideTagSkills()
    {
        const auto fusionPapyrus = GetModuleHandleW(L"FusionPapyrus.dll");
        using SetProviderFn = void (*)(bool (*)(const RE::ActorValueInfo*), void (*)(const RE::ActorValueInfo*, bool));
        const auto setProvider = fusionPapyrus ? reinterpret_cast<SetProviderFn>(GetProcAddress(fusionPapyrus, "FusionPapyrus_SetTagSkillProvider")) : nullptr;
        if (setProvider) setProvider(b21lotw::skills::IsTagged, b21lotw::skills::SetTagged);
    }

    void OnMessage(F4SE::MessagingInterface::Message* message)
    {
        if (!message) return;
        switch (message->type) {
        case F4SE::MessagingInterface::kPostLoad:
            ProvideTagSkills();
            break;
        case F4SE::MessagingInterface::kGameDataReady:
            if (!message->data) break;
            fusionframework::translations::Load("B21_LegendsOfTheWasteland");
            b21lotw::recordtext::Apply();
            b21lotw::armor_ratings::Apply();
            b21lotw::survival_food::Apply();
            b21lotw::dialogue_repairs::Apply();
            b21lotw::gore_debris::Apply();
            b21lotw::room_fog::Apply();
            b21lotw::person_xp::Apply();
            b21lotw::follow_packages::Apply();
            InstallFeatures();
            RegisterRepairKit();
            b21lotw::faction_reciprocity::Apply();
            b21lotw::settings::RegisterPage();
            break;
        case F4SE::MessagingInterface::kPreLoadGame:
            ResetGameState();
            break;
        case F4SE::MessagingInterface::kNewGame:
            ResetGameState();
            b21lotw::faction_reciprocity::Apply();
            b21lotw::skills::NewGame();
            b21lotw::skills::Refresh();
            break;
        case F4SE::MessagingInterface::kPostLoadGame:
            // A save carrying reaction changes for a faction replaces its whole list (TESReactionForm::LoadGame).
            b21lotw::faction_reciprocity::Apply();
            b21lotw::person_xp::Apply();
            b21lotw::skills::AdoptUnsetSave();
            b21lotw::skills::Refresh();
            b21lotw::script::PostLoad();
            b21lotw::dialogue_repairs::LoadedGame();
            break;
        default:
            break;
        }
    }

    void Revert(const F4SE::SerializationInterface*)
    {
        ResetGameState();
        b21lotw::skills::Revert();
        b21lotw::script::Revert();
        b21lotw::minigames::Revert();
    }

    void Save(const F4SE::SerializationInterface* serialization)
    {
        b21lotw::skills::Save(serialization);
        b21lotw::script::Save(serialization);
        b21lotw::minigames::Save(serialization);
    }

    void Load(const F4SE::SerializationInterface* serialization)
    {
        std::uint32_t type{}, version{}, length{};
        while (serialization->GetNextRecordInfo(type, version, length)) {
            if (!b21lotw::skills::Load(serialization, type, version, length) &&
                !b21lotw::script::Load(serialization, type, version, length) &&
                !b21lotw::minigames::Load(serialization, type, version, length)) REX::WARN("co-save record {:08X} not recognized", type);
        }
    }
}

extern "C" F4SE::PluginVersionData F4SEPlugin_Version;

// Old-gen (1.10.163) loader path; NG/AE F4SE read the version data instead. Mirrors Tales.
F4SE_EXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
    if (!a_f4se || !a_info || a_f4se->IsEditor()) return false;
    if (a_f4se->RuntimeVersion() != F4SE::RUNTIME_1_10_163) return false;
    a_info->infoVersion = F4SE::PluginInfo::kVersion;
    a_info->name = kName;
    a_info->version = F4SEPlugin_Version.pluginVersion;
    return true;
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
    F4SE::Init(a_f4se, {.log = false});
    fusionframework::log::Init(kName);
    REX::INFO("{} loaded (runtime {:08X})", kName, a_f4se->RuntimeVersion().pack());
    // Nothing else is registered when FusionFramework.dll is missing or too old.
    if (!fusionframework::require::Check("Legends of the Wasteland", {fusionframework::require::kFramework}).empty()) {
        return true;
    }
    fusionframework::require::Check("Legends of the Wasteland", {{"FusionPapyrus.dll", "FusionPapyrus_Release4", "Fusion Papyrus", FUSION_PACK_VERSION(4, 1, 0)}});
    b21lotw::i18n::textSource = [](std::string_view english) { return fusionframework::translations::Text(english); };
    // Registered at load: the Papyrus interface queues the callback until the VM exists.
    const auto* papyrus = F4SE::GetPapyrusInterface();
    if (!papyrus || !papyrus->Register(b21lotw::clock::Register) || !papyrus->Register(b21lotw::creature::Register) ||
        !papyrus->Register(b21lotw::skills::Register) || !papyrus->Register(b21lotw::script::Register) ||
        !papyrus->Register(b21lotw::minigames::Register) || !papyrus->Register(b21lotw::speech::Register)) {
        REX::CRITICAL("Papyrus registration failed; B21_ConversionClock / B21_ConversionCreature / B21_LotW_Skills / B21_LotW_Script / B21_LotW_Minigames natives unavailable");
        return false;
    }
    b21lotw::alternatestart::Register();
    if (const auto* serialization = F4SE::GetSerializationInterface()) {
        serialization->SetUniqueID('B21L');
        serialization->SetRevertCallback(Revert);
        serialization->SetSaveCallback(Save);
        serialization->SetLoadCallback(Load);
    }
    const auto* messaging = F4SE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnMessage)) {
        REX::CRITICAL("RegisterListener failed; converted runtime features disabled");
        return false;
    }
    return true;
}
