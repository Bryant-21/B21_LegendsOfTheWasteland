#include "pch.h"
#include "FollowPackages.h"

#include "fusionframework/FormLookup.h"

#include <RE/T/TESPackage.h>

namespace b21lotw::follow_packages
{
    namespace
    {
        // Fallout 4's FollowNPC, which converted Follow packages use, does nothing when its target is the player.
        constexpr RE::TESFormID kFollowNpc = 0x023D36;
        // B21_LotW_FollowPlayer: the same template without that condition.
        constexpr RE::TESFormID kFollowPlayer = 0x000811;
        constexpr std::int8_t kCustomPackage = 18;

        struct CustomPackageData
        {
            std::byte pad00[0x20];
            void* procedureTree;             // 20
            void* nameMap;                   // 28
            RE::TESPackage* templateParent;  // 30
        };
        static_assert(offsetof(CustomPackageData, templateParent) == 0x30);

        CustomPackageData* Data(RE::TESPackage* package) { return reinterpret_cast<CustomPackageData*>(package->packData); }
    }

    void Apply()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        const auto* followNpc = fusionframework::forms::LookupForm<RE::TESPackage>(kFollowNpc, "Fallout4.esm");
        auto* followPlayer = fusionframework::forms::LookupForm<RE::TESPackage>(kFollowPlayer, "B21_LegendsOfTheWasteland.esp");
        if (!data || !followNpc || !followPlayer || !followPlayer->packData) {
            REX::WARN("follow packages: B21_LegendsOfTheWasteland.esp is not loaded or too old; people do not follow the player");
            return;
        }
        std::uint32_t packages = 0;
        for (auto* package : data->GetFormArray<RE::TESPackage>()) {
            const auto* file = package ? package->GetFile(0) : nullptr;
            if (!file || (_stricmp(file->filename, "FNV.esm") != 0 && _stricmp(file->filename, "FO3.esm") != 0)) continue;
            if (package->data.packType != kCustomPackage || !package->packData || Data(package)->templateParent != followNpc) continue;
            Data(package)->templateParent = followPlayer;
            Data(package)->procedureTree = Data(followPlayer)->procedureTree;
            ++packages;
        }
        REX::INFO("follow packages: {} converted packages can follow the player", packages);
    }
}
