#include "pch.h"
#include "PersonXp.h"
#include "PersonXpRules.h"

#include <RE/T/TESNPC.h>
#include <RE/T/TESRace.h>

namespace b21lotw::person_xp
{
    void Apply()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return;
        constexpr RE::TESFormID kHumanChildRace = 0x11D83F;
        std::uint32_t people = 0;
        for (auto* npc : data->GetFormArray<RE::TESNPC>()) {
            const auto* file = npc ? npc->GetFile(0) : nullptr;
            if (!file || (_stricmp(file->filename, "FNV.esm") != 0 && _stricmp(file->filename, "FO3.esm") != 0)) continue;
            // A race from a template list is only known once the person appears; what stands here until then says nothing.
            const auto* race = npc->formRace;
            const bool raceKnown = !npc->actorData.templateUseFlags.any(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kTraits);
            if (race && (race->formID == kHumanChildRace || (raceKnown && race->data.xpValue != 0))) continue;
            // A later conversion carries the experience itself.
            auto& actor = npc->actorData;
            if (actor.xpValueOffset != 0) continue;
            actor.xpValueOffset = ForLevel(actor.actorBaseFlags.any(RE::ACTOR_BASE_DATA::Flag::kPCLevelMult) ? actor.calcLevelMin : actor.level);
            ++people;
        }
        REX::INFO("person experience: {} converted people pay experience again", people);
    }
}
