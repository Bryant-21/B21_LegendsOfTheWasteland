#include "pch.h"
#include "CreatureMovement.h"
#include "GameIDs.h"
#include "PropertySequences.h"

namespace b21lotw::movement
{
    namespace
    {
        std::unordered_map<const RE::TESRace*, Profile> races;

        std::uintptr_t ResolveGraph(void* character)
        {
            if (!character) {
                return 0;
            }
            const auto graph = *reinterpret_cast<const std::uintptr_t*>(static_cast<const std::byte*>(character) + 0x80);
            if (!graph) {
                return 0;
            }
            return *reinterpret_cast<const std::uintptr_t*>(graph + 0x30);
        }

        RE::Actor* ResolveActor(std::uintptr_t ownerGraph)
        {
            if (!ownerGraph) {
                return nullptr;
            }
            const auto owner = *reinterpret_cast<const std::uintptr_t*>(ownerGraph + 0x380);
            return owner && *reinterpret_cast<const std::uint8_t*>(owner + 0x1A) == 65 ? reinterpret_cast<RE::Actor*>(owner) : nullptr;
        }

        bool Accepts(void* character)
        {
            const auto* actor = ResolveActor(ResolveGraph(character));
            return actor && races.contains(actor->race);
        }

        void Observe(void* character, std::span<const property_sequences::ClipSample> samples)
        {
            const auto graph = ResolveGraph(character);
            auto* actor = ResolveActor(graph);
            if (!actor) {
                return;
            }
            const auto found = races.find(actor->race);
            if (found == races.end()) {
                return;
            }
            static const RE::BSFixedString variable("B21SourceMovementAttackGroup");
            using SlotFn = std::int32_t* (*)(std::uintptr_t, const RE::BSFixedString&);
            static REL::Relocation<SlotFn> getSlot{ ids::AnimationGraphVariableSlot };
            // Already on the graph worker: write its root slot without reentering holder update locks.
            const auto group = OpeningGroup(found->second.clips, samples);
            if (auto* slot = getSlot(graph, variable)) {
                *slot = group;
            }
            static const RE::BSFixedString activeVariable("B21SourceAttackActive");
            static const RE::BSFixedString movementVariable("B21SourceMovementActive");
            const auto* active = getSlot(graph, activeVariable);
            const auto* movementActive = getSlot(graph, movementVariable);
            const auto refresh = OpeningGateRefresh(active ? std::optional{*active} : std::nullopt,
                movementActive ? std::optional{*movementActive} : std::nullopt, group);
            if (refresh) {
                for (const auto& gate : found->second.openingGates) {
                    if (auto* slot = getSlot(graph, RE::BSFixedString(gate.c_str()))) {
                        *slot = *refresh;
                    }
                }
            }
        }
    }

    void Register(std::unordered_map<const RE::TESRace*, Profile> prepared)
    {
        if (prepared.empty()) {
            return;
        }
        races = std::move(prepared);
        property_sequences::RegisterClipObserver(Accepts, Observe);
    }
}