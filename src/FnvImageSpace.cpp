#include "pch.h"
#include "FnvImageSpace.h"
#include "FnvImageSpaceRules.h"
#include "GameIDs.h"
#include "Catalog.h"

#include "fusionframework/Hooks.h"
#undef ERROR
#undef min
#undef max
#include <nlohmann/json.hpp>

namespace b21lotw::fnv_imagespace
{
    namespace
    {
        using ApplyFunction = void (*)(RE::TESImageSpaceModifier*, float, float, RE::NiAVObject*);
        using ManagerFunction = void (*)(RE::ImageSpaceManager*);
        ApplyFunction originalApply{};
        ManagerFunction originalReset{};
        ManagerFunction originalFinish{};
        std::unordered_map<const RE::TESImageSpaceModifier*, std::vector<CurvePoint>> modifiers;
        thread_local float luminanceMultiplier = 1.0F;

        static_assert(offsetof(RE::ImageSpaceManager, currentEOFData) == 0x80);
        static_assert(offsetof(RE::ImageSpaceBaseData, cinematicData) == 0x24);

        void Apply(RE::TESImageSpaceModifier* modifier, float age, float strength, RE::NiAVObject* target)
        {
            originalApply(modifier, age, strength, target);
            if (const auto found = modifiers.find(modifier); found != modifiers.end()) {
                luminanceMultiplier = ApplyMultiplier(luminanceMultiplier, Evaluate(found->second, age), strength);
            }
        }

        void ResetToBase(RE::ImageSpaceManager* manager)
        {
            luminanceMultiplier = 1.0F;
            originalReset(manager);
        }

        void Finish(RE::ImageSpaceManager* manager)
        {
            originalFinish(manager);
            auto& cinematic = manager->currentEOFData.baseData.cinematicData;
            ApplyLuminancePivot(luminanceMultiplier, cinematic.contrast, cinematic.brightness);
            luminanceMultiplier = 1.0F;
        }

        void LoadCatalog(const nlohmann::json& catalog)
        {
            if (catalog.at("version").get<int>() != 1) {
                throw std::runtime_error("Unsupported FNV image-space catalog version");
            }
            decltype(modifiers) staged;
            for (const auto& entry : catalog.at("modifiers")) {
                const auto key = entry.at("modifier").get<std::string>();
                auto* modifier = catalog::Require<RE::TESImageSpaceModifier>(entry.at("modifier"), "image-space modifier");
                if (!modifier->data.animatable) {
                    throw std::runtime_error("FNV image-space catalog requires an animated IMAD " + key);
                }
                std::vector<CurvePoint> curve;
                for (const auto& point : entry.at("average_luminance_multiplier")) {
                    const CurvePoint value{ point.at("time").get<float>(), point.at("value").get<float>() };
                    if (!std::isfinite(value.time) || !std::isfinite(value.value) || value.value <= 0 || value.value > 1 ||
                        (!curve.empty() && value.time <= curve.back().time)) {
                        throw std::runtime_error("Invalid source luminance multiplier curve " + key);
                    }
                    curve.push_back(value);
                }
                if (curve.empty() || modifiers.contains(modifier) || !staged.emplace(modifier, std::move(curve)).second) {
                    throw std::runtime_error("Empty or duplicate FNV image-space curve " + key);
                }
            }
            modifiers.merge(staged);
        }
    }

    void Reset()
    {
        luminanceMultiplier = 1.0F;
    }

    bool Install()
    {
        static bool installed{};
        if (installed) {
            return true;
        }
        for (const auto& document : catalog::Load("FnvImageSpace")) {
            try {
                LoadCatalog(document.json);
            } catch (const std::exception& error) {
                REX::ERROR("FnvImageSpace/{}: {}; catalog skipped", document.owner, error.what());
            }
        }
        if (modifiers.empty()) {
            return true;
        }
        const fusionframework::hooks::Hook hooks[]{
            { ids::ImageSpaceModifierApply, reinterpret_cast<void*>(&Apply), reinterpret_cast<void**>(&originalApply) },
            { ids::ImageSpaceResetToBase, reinterpret_cast<void*>(&ResetToBase), reinterpret_cast<void**>(&originalReset) },
            { ids::ImageSpaceFinishApply, reinterpret_cast<void*>(&Finish), reinterpret_cast<void**>(&originalFinish) }
        };
        if (!fusionframework::hooks::Install(hooks, "FNV image-space")) {
            return false;
        }
        installed = true;
        REX::INFO("FNV source image-space luminance active for {} converted modifiers", modifiers.size());
        return true;
    }
}