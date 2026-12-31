#include "pch.h"
#include "RoomFog.h"

#include "fusionframework/FormLookup.h"

#include <RE/B/BGSLightingTemplate.h>
#include <RE/T/TESObjectCELL.h>

namespace b21lotw::room_fog
{
    namespace
    {
        // New Vegas and Fallout 3 mix fog into the finished picture, Fallout 4 into linear light, where thin fog hides a dark
        // room. Same factor as BACUP's INTERIOR_FOG_POWER_SCALE.
        constexpr float kPowerScale = 1.8F;

        // Both games have this template. A later conversion has scaled its fog power already.
        bool KeepsSourceFog(const char* plugin)
        {
            const auto* probe = fusionframework::forms::LookupForm<RE::BGSLightingTemplate>(0x08F58B, plugin);
            return probe && std::abs(probe->data.fogPower - 0.84F) < 0.001F;
        }
    }

    void Apply()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return;
        const bool fnv = KeepsSourceFog("FNV.esm");
        const bool fo3 = KeepsSourceFog("FO3.esm");
        if (!fnv && !fo3) return;
        const auto affected = [&](const RE::TESForm* form) {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file && ((fnv && _stricmp(file->filename, "FNV.esm") == 0) || (fo3 && _stricmp(file->filename, "FO3.esm") == 0));
        };
        std::uint32_t templates = 0;
        for (auto* lighting : data->GetFormArray<RE::BGSLightingTemplate>()) {
            if (!affected(lighting)) continue;
            lighting->data.fogPower *= kPowerScale;
            ++templates;
        }
        std::uint32_t rooms = 0;
        for (auto* cell : data->interiorCells) {
            if (!affected(cell) || !cell->IsInterior() || !cell->cellData.interior) continue;
            cell->cellData.interior->fogPower *= kPowerScale;
            ++rooms;
        }
        REX::INFO("room fog: thinned in {} converted rooms and {} lighting templates", rooms, templates);
    }
}
