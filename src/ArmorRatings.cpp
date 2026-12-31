#include "pch.h"
#include "ArmorRatings.h"
#include "ArmorRatingRules.h"

#include "fusionframework/FormLookup.h"

namespace b21lotw::armor_ratings
{
    void Apply()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* physical = fusionframework::forms::LookupForm<RE::BGSDamageType>(0x060A87, "Fallout4.esm");
        auto* energy = fusionframework::forms::LookupForm<RE::BGSDamageType>(0x060A81, "Fallout4.esm");
        if (!data || !physical || !energy) return;
        std::uint32_t corrected = 0;
        for (auto* armor : data->GetFormArray<RE::TESObjectARMO>()) {
            const auto* file = armor ? armor->GetFile(0) : nullptr;
            if (!file || (_stricmp(file->filename, "FNV.esm") != 0 && _stricmp(file->filename, "FO3.esm") != 0)) continue;
            auto& stats = armor->armorData;
            Armor found{ .rating = stats.rating };
            RE::BSTTuple<RE::TESForm*, RE::BGSTypedFormValuePair::SharedVal>* row = nullptr;
            if (stats.damageTypes) {
                for (auto& type : *stats.damageTypes) {
                    if (type.first == energy) found.energy = true;
                    if (type.first == physical) {
                        found.physical = type.second.i;
                        row = &type;
                    }
                }
            }
            const auto rating = Corrected(found);
            if (!rating) continue;
            stats.rating = *rating;
            if (row) {
                row->first = energy;
                row->second.i = *rating;
            } else {
                if (!stats.damageTypes) stats.damageTypes = new RE::BGSTypedFormValuePair::Array();
                stats.damageTypes->push_back({ energy, { .i = *rating } });
            }
            ++corrected;
        }
        if (corrected) REX::INFO("armor ratings: {} converted armors put on Fallout 4's scale", corrected);
    }
}
