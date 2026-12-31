#include "pch.h"
#include "RecordText.h"
#include "UiText.h"

#include "fusionframework/FormLookup.h"

namespace b21lotw::recordtext
{
    namespace
    {
        constexpr auto kPlugin = "B21_LegendsOfTheWasteland.esp";

        void NameMarker(RE::TESFormID id, const std::string& name)
        {
            auto* ref = fusionframework::forms::LookupForm<RE::TESObjectREFR>(id, kPlugin);
            auto* marker = ref && ref->extraList ? ref->extraList->GetByType<RE::ExtraMapMarker>() : nullptr;
            if (marker && marker->mapMarkerData) marker->mapMarkerData->fullName = name;
        }
    }

    void Apply()
    {
        if (auto* door = fusionframework::forms::LookupForm<RE::TESObjectDOOR>(0x806, kPlugin)) door->fullName = i18n::Text("Vertibird");
        if (auto* bench = fusionframework::forms::LookupForm<RE::TESFurniture>(0x803, kPlugin)) bench->fullName = i18n::Text("Crafting");
        NameMarker(0x80B, i18n::Text("Vertibird Pad"));
        NameMarker(0x810, i18n::Text("Vertibird Pad"));
        // Only an English name is replaced: the game's own, in its language, is already right.
        auto* commonwealth = fusionframework::forms::LookupForm<RE::TESWorldSpace>(0x3C, "Fallout4.esm");
        if (commonwealth && std::string_view{commonwealth->fullName.c_str()} == "Commonwealth") commonwealth->fullName = i18n::Text("Commonwealth");
    }
}
