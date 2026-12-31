#include "pch.h"
#include "ConversionCreature.h"
#include "GameIDs.h"

#include <RE/B/BGSBodyPart.h>
#include <RE/B/BGSBodyPartData.h>
#include <RE/B/BSScriptUtil.h>
#include <RE/B/BSScript_IVirtualMachine.h>

namespace b21lotw::creature
{
    namespace
    {
        constexpr const char* partNames[] = {
            "Torso", "Head1", "Eye1", "LookAt1", "FlyGrab", "Head2",
            "LeftArm1", "LeftArm2", "RightArm1", "RightArm2",
            "LeftLeg1", "LeftLeg2", "LeftLeg3", "RightLeg1", "RightLeg2", "RightLeg3",
            "Brain", "Weapon"
        };

        bool IsLimbGone(std::monostate, RE::Actor* actor, std::int32_t sourcePart)
        {
            const auto targetPart = TargetBodyPart(sourcePart);
            if (!actor || targetPart < 0) {
                return false;
            }
            using Function = bool (*)(RE::TESObjectREFR*, RE::BGSBodyPartDefs::LIMB_ENUM);
            static REL::Relocation<Function> getDismembered{ ids::GetDismembered };
            return getDismembered(actor, static_cast<RE::BGSBodyPartDefs::LIMB_ENUM>(targetPart));
        }

        void KillActorWithLimb(RE::BSScript::IVirtualMachine& vm, std::uint32_t stackID,
            std::monostate, RE::Actor* actor, RE::Actor* killer, std::int32_t sourcePart)
        {
            if (!actor) {
                return;
            }
            using KillFunction = void (*)(RE::Actor*, RE::Actor*, float, bool, bool);
            static REL::Relocation<KillFunction> kill{ ids::ActorKill };
            if (!actor->IsDead(false)) {
                kill(actor, killer, 0.0f, true, false);
            }
            const auto targetPart = TargetBodyPart(sourcePart);
            if (targetPart < 0 || !actor->currentProcess) {
                return;
            }
            const auto* bodyParts = actor->GetBodyPartData();
            const auto* selected = bodyParts ? bodyParts->partArray[targetPart] : nullptr;
            if (!selected) {
                return;
            }
            using DismemberFunction = void (*)(RE::BSScript::IVirtualMachine*, std::uint32_t,
                RE::Actor*, const RE::BSFixedString&, bool, bool, bool);
            static REL::Relocation<DismemberFunction> dismember{ ids::ActorDismember };
            for (std::size_t index = 0; index < std::size(partNames); ++index) {
                const auto* part = bodyParts->partArray[index];
                if (!part || (part->data.flags & 0x09) == 0) {
                    continue;
                }
                if (part != selected && (!selected->data.actorValue || part->data.actorValue != selected->data.actorValue)) {
                    continue;
                }
                const bool explode = (part->data.flags & 0x08) != 0;
                // The native Papyrus entry owns HitData construction and the queued gore operation.
                dismember(&vm, stackID, actor, RE::BSFixedString(partNames[index]), explode, !explode, false);
            }
        }

        // FNV SetForceSneak is a retained flag, not a sneak request. FO4's own SetForceSneak console
        // command does exactly this on OG and AE: bit 30 of Actor+0x130 (ActorState+8).
        void SetForceSneak(std::monostate, RE::Actor* actor, bool force)
        {
            if (actor) {
                static_cast<RE::ActorState*>(actor)->forceSneak = force;
            }
        }
    }

    bool Register(RE::BSScript::IVirtualMachine* vm)
    {
        vm->BindNativeMethod("B21_ConversionCreature", "SetForceSneak", SetForceSneak, false, false);
        vm->BindNativeMethod("B21_ConversionCreature", "IsLimbGone", IsLimbGone, false, false);
        vm->BindNativeMethod("B21_ConversionCreature", "KillActorWithLimb", KillActorWithLimb, false, false);
        return true;
    }
}