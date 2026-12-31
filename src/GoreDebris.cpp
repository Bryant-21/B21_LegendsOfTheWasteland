#include "pch.h"
#include "GoreDebris.h"

#include <RE/B/BGSDebris.h>

namespace b21lotw::gore_debris
{
    namespace
    {
        // CommonLib only names this struct.
        struct DebrisData
        {
            std::byte     modelInfo[0x48];  // 00
            const char*   fileName;         // 48
            std::uint8_t  srgbTextures;     // 50
            std::int8_t   percentage;       // 51
            std::uint8_t  flags;            // 52
        };
        static_assert(offsetof(DebrisData, fileName) == 0x48 && offsetof(DebrisData, flags) == 0x52);

        constexpr std::uint8_t hasCollision = 1;
    }

    void Apply()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return;
        std::uint32_t corrected = 0;
        for (auto* debris : data->GetFormArray<RE::BGSDebris>()) {
            const auto* file = debris ? debris->GetFile(0) : nullptr;
            if (!file || (_stricmp(file->filename, "FNV.esm") != 0 && _stricmp(file->filename, "FO3.esm") != 0)) continue;
            for (auto* entry : debris->dataList) {
                auto* piece = reinterpret_cast<DebrisData*>(entry);
                if (!piece || !piece->fileName || (piece->flags & hasCollision) != 0) continue;
                // The game takes a piece without this flag for a particle effect and draws it ten times larger. All gore
                // models of both games have collision, but the source records miss the flag on two of them.
                if (!std::string_view(piece->fileName).contains("\\Gore\\")) continue;
                piece->flags |= hasCollision;
                ++corrected;
            }
        }
        if (corrected) REX::INFO("gore debris: {} converted pieces are no longer drawn ten times too large", corrected);
    }
}
