#include "pch.h"
#include "SurvivalFood.h"
#include "SurvivalFoodRules.h"

#include "fusionframework/FormLookup.h"
#include "fusionframework/SurvivalFood.h"

#include <unordered_map>

namespace b21lotw::survival_food
{
    namespace
    {
        std::unordered_map<std::uint32_t, std::int32_t> values;

        struct Effects
        {
            const RE::EffectSetting *starvation{}, *dehydration{}, *dries{};
        };

        struct Amounts
        {
            float starvation{}, dehydration{}, dries{};
        };

        // The strongest of several: New Vegas adds a small second one for a perk or skill.
        Amounts AmountsOf(const RE::AlchemyItem& item, const Effects& effects)
        {
            Amounts found;
            for (const auto* effect : item.listOfEffects) {
                if (!effect || !effect->effectSetting) continue;
                for (const auto& [setting, amount] : { std::pair{ effects.starvation, &found.starvation }, std::pair{ effects.dehydration, &found.dehydration },
                         std::pair{ effects.dries, &found.dries } }) {
                    if (effect->effectSetting == setting) *amount = std::max(*amount, effect->data.magnitude);
                }
            }
            return found;
        }

        // The game casts a water's drink spell for a sink, a fountain or a pool. Survival hears of it only through an effect that
        // Fallout 4's own drink spells carry and older conversions lack.
        void MakeWatersQuench(RE::TESDataHandler& data)
        {
            using fusionframework::forms::LookupForm;
            const auto effectOf = [](std::uint32_t spellID, std::uint32_t effectID) -> RE::EffectItem* {
                const auto* spell = LookupForm<RE::SpellItem>(spellID, "Fallout4.esm");
                const auto* setting = LookupForm<RE::EffectSetting>(effectID, "Fallout4.esm");
                if (!spell || !setting) return nullptr;
                const auto found = std::ranges::find_if(spell->listOfEffects, [setting](const auto* effect) { return effect && effect->effectSetting == setting; });
                return found == spell->listOfEffects.end() ? nullptr : *found;
            };
            auto* clean = effectOf(0x0B1ECD, 0x000889);  // WaterFountainCleanDrinking, HC_DrinkWaterEffect
            auto* dirty = effectOf(0x024FBF, 0x249F4D);  // WaterRadiationDrinking, HC_DrinkDirtyWaterEffect
            if (!clean || !dirty) return;
            std::size_t changed = 0;
            for (const auto* water : data.GetFormArray<RE::TESWaterForm>()) {
                auto* spell = water ? water->consumeSpell : nullptr;
                const auto* file = spell ? spell->GetFile(0) : nullptr;
                if (!file || (_stricmp(file->filename, "FNV.esm") != 0 && _stricmp(file->filename, "FO3.esm") != 0)) continue;
                const auto has = [spell](auto&& matches) {
                    return std::ranges::any_of(spell->listOfEffects, [&](const auto* effect) { return effect && effect->effectSetting && matches(*effect->effectSetting); });
                };
                if (has([&](const auto& setting) { return &setting == clean->effectSetting || &setting == dirty->effectSetting; })) continue;
                constexpr std::uint32_t kRadiationEffect = 0x020516;  // the same in both games
                spell->listOfEffects.push_back(has([](const auto& setting) { return (setting.GetFormID() & 0xFFFFFF) == kRadiationEffect; }) ? dirty : clean);
                ++changed;
            }
            if (changed) REX::INFO("survival food: {} converted drink spells of sinks, fountains and pools quench thirst", changed);
        }
    }

    std::int32_t ValueOf(std::uint32_t formID)
    {
        const auto found = values.find(formID);
        return found == values.end() ? -1 : found->second;
    }

    void Apply()
    {
        using fusionframework::forms::LookupForm;
        auto* data = RE::TESDataHandler::GetSingleton();
        if (data) MakeWatersQuench(*data);
        const auto keyword = [](std::uint32_t id) { return LookupForm<RE::BGSKeyword>(id, "Fallout4.esm"); };
        auto* food = keyword(0x055ECC);         // ObjectTypeFood
        auto* furnWater = keyword(0x055ECB);    // AnimFurnWater
        auto* water = keyword(0x0F4AED);        // ObjectTypeWater
        auto* cola = keyword(0x249F30);         // ObjectTypeNukaCola
        auto* alcohol = keyword(0x10C416);      // ObjectTypeAlcohol
        auto* drink = keyword(0x0F4AEC);        // ObjectTypeDrink
        auto* caffeinated = keyword(0x249F31);  // ObjectTypeCaffeinated
        auto* chem = keyword(0x0F4AE7);         // ObjectTypeChem
        auto* quenches = keyword(0x000884);     // HC_SustenanceType_QuenchesThirst
        auto* dries = keyword(0x000883);        // HC_SustenanceType_IncreasesThirst
        if (!data || !food || !furnWater || !water || !cola || !alcohol || !drink || !caffeinated || !chem || !quenches || !dries) return;
        const Effects effects{ LookupForm<RE::EffectSetting>(0x162BCC, "FNV.esm"), LookupForm<RE::EffectSetting>(0x161F36, "FNV.esm"),
            LookupForm<RE::EffectSetting>(0x162BCB, "FNV.esm") };

        struct Entry
        {
            RE::AlchemyItem* form;
            Item item;
        };
        std::vector<Entry> entries;
        for (auto* form : data->GetFormArray<RE::AlchemyItem>()) {
            const auto* file = form ? form->GetFile(0) : nullptr;
            const bool fo3 = file && _stricmp(file->filename, "FO3.esm") == 0;
            if (!fo3 && (!file || _stricmp(file->filename, "FNV.esm") != 0)) continue;
            Item item{ .id = form->GetFormID() & 0xFFFFFF, .fo3 = fo3, .price = form->data.costOverride };
            if (form->HasKeyword(cola)) item.kind = Kind::kCola;
            else if (form->HasKeyword(furnWater)) item.kind = Kind::kWater;
            else if (form->HasKeyword(alcohol)) item.kind = Kind::kAlcohol;
            else if (form->HasKeyword(food)) item.kind = Kind::kFood;
            // Both games number their shared items alike; above that range each has its own add-ons.
            constexpr std::uint32_t kFirstAddOnID = 0x500000;
            const auto* source = fo3 && item.id < kFirstAddOnID ? LookupForm<RE::AlchemyItem>(item.id, "FNV.esm") : form;
            const auto amounts = AmountsOf(source ? *source : *form, effects);
            item.starvation = amounts.starvation;
            item.dehydration = amounts.dehydration;
            item.dries = amounts.dries;
            entries.push_back({ form, item });
        }
        for (const auto& [form, item] : entries) {
            const auto set = [form](RE::BGSKeyword* entry, bool wanted) {
                if (form->HasKeyword(entry) == wanted) return;
                if (wanted) form->AddKeyword(entry);
                else form->RemoveKeyword(entry);
            };
            const auto result = Evaluate(item);
            const bool ofNoKind = result.kind == Kind::kOther;
            if (ofNoKind && !result.quenches && item.kind == Kind::kOther) continue;
            set(food, result.kind == Kind::kFood);
            if (ofNoKind && item.kind == Kind::kFood) {
                constexpr std::uint32_t kFoodItem = 0x2;
                form->data.flags &= ~kFoodItem;
            }
            if (result.kind == Kind::kFood) set(chem, false);
            if (result.kind == Kind::kWater) {
                set(furnWater, true);
                set(water, true);
            } else {
                set(quenches, result.quenches);
            }
            if (result.kind == Kind::kAlcohol || result.kind == Kind::kCoffee) set(drink, true);
            if (result.kind == Kind::kAlcohol) set(alcohol, true);
            if (result.kind == Kind::kCoffee) set(caffeinated, true);
            set(dries, result.dries);
            if (!ofNoKind || result.quenches) values.emplace(form->GetFormID(), result.value);
        }
        if (values.empty()) return;
        if (!std::ranges::all_of(values, [](const auto& entry) { return fusionframework::survivalfood::SetValue(entry.first, entry.second); })) {
            REX::ERROR("survival food: this Fusion Framework can't count converted food");
            return;
        }
        REX::INFO("survival food: {} converted foods and drinks count by New Vegas' amounts", values.size());
    }
}
