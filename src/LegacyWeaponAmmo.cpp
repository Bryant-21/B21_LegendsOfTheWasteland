#include "pch.h"
#include "LegacyWeaponAmmo.h"
#include "Catalog.h"

#include "fusionframework/ActorUpdate.h"
#undef ERROR

namespace b21lotw::legacy_weapon_ammo
{
    namespace
    {
        std::unordered_map<const RE::TESObjectWEAP*, std::uint8_t> unitsPerShot;

        // Multiplies the shot count once and lets the native function keep its magazine, inventory,
        // NPC/infinite-ammo and ammo-health branches.
        void UseAmmo(RE::Actor&, const RE::BGSObjectInstance* item, std::uint32_t, std::uint32_t& shots)
        {
            if (item && item->object && item->object->GetFormType() == RE::ENUM_FORM_ID::kWEAP) {
                const auto found = unitsPerShot.find(static_cast<RE::TESObjectWEAP*>(item->object));
                if (found != unitsPerShot.end()) {
                    shots = UnitsForShots(shots, found->second);
                }
            }
        }
    }

    bool Install()
    {
        static bool installed{};
        if (installed) {
            return true;
        }
        for (const auto& document : catalog::Load("LegacyWeaponAmmo")) {
            try {
                std::unordered_map<const RE::TESObjectWEAP*, std::uint8_t> staged;
                for (const auto& profile : ReadCatalog(document.json)) {
                    auto* weapon = catalog::Require<RE::TESObjectWEAP>(profile.weapon, "legacy ammunition weapon");
                    const auto existing = unitsPerShot.find(weapon);
                    const auto [found, inserted] = staged.emplace(weapon, profile.unitsPerShot);
                    if ((!inserted && found->second != profile.unitsPerShot) ||
                        (existing != unitsPerShot.end() && existing->second != profile.unitsPerShot)) {
                        throw std::runtime_error("Conflicting legacy ammunition weapon " + profile.weapon);
                    }
                }
                unitsPerShot.merge(staged);
            } catch (const std::exception& error) {
                REX::ERROR("LegacyWeaponAmmo/{}: {}; catalog skipped", document.owner, error.what());
            }
        }
        if (unitsPerShot.empty()) {
            return true;
        }
        // Ahead of Northern Fables' mounted crossbow clip (200).
        fusionframework::actors::BeforeAmmo(100, &UseAmmo);
        if (!fusionframework::actors::Install()) {
            unitsPerShot.clear();
            return false;
        }
        installed = true;
        REX::INFO("FNV multi-unit ammunition active for {} weapons", unitsPerShot.size());
        return true;
    }
}
