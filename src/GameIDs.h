#pragma once

// Address Library IDs missing from upstream commonlibf4, as {OG 1.10.163, NG, AE}.
namespace b21lotw::ids
{
    inline constexpr REL::ID TESQuestIsRunning{ 217396, 2192471, 2192471 };
    inline constexpr REL::ID UpdateVMTime{ 1304916, 2251301, 2251301 };
    inline constexpr REL::ID GetDismembered{ 957917, 2201105, 2201105 };
    inline constexpr REL::ID ActorKill{ 1523716, 2229715, 2229715 };
    inline constexpr REL::ID ActorDismember{ 696644, 2251582, 2251582 };
    inline constexpr REL::ID CalcAttackChance{ 972966, 2248192, 2248192 };
    inline constexpr REL::ID CombatInventoryAddObject{ 966474, 2238352, 2238352 };
    inline constexpr REL::ID CombatInventoryUpdate{ 1212791, 2238323, 2238323 };
    inline constexpr REL::ID CombatInventoryInitialize{ 190057, 2238322, 2238322 };
    // float Actor::IsPointDeepUnderWater(const NiPoint3&, TESObjectCELL*, ObjectRefHandle* waterRef): the depth of the point as
    // a share of the actor's height. 1.10.163 0xD86F30, NG 1.10.984 0xBEADD0, AE 1.11.240 0xC70DA0.
    inline constexpr REL::ID IsPointDeepUnderWater{ 44316, 2229864, 2229864 };
    inline constexpr REL::ID SendRadiationDamage{ 347308, 2201767, 2201767 };
    inline constexpr REL::ID UpdateRadiationHUD{ 980794, 2221897, 2221897 };
    inline constexpr REL::ID UpdateRadiationSound{ 1388991, 2221904, 2221904 };
    inline constexpr REL::ID BroadcastRadiationMagnitude{ 1350969, 2221961, 2221961 };
    inline constexpr REL::ID BroadcastRadiationSourceCount{ 394109, 2221960, 2221960 };
    inline constexpr REL::ID ActorGetLookAtTarget{ 1201082, 2230288, 2230288 };
    inline constexpr REL::ID ActorGetLooking{ 637234, 2230028, 2230028 };
    inline constexpr REL::ID ImageSpaceModifierApply{ 62028, 2199986, 2199986 };
    inline constexpr REL::ID ImageSpaceResetToBase{ 1438195, 2316610, 2316610 };
    inline constexpr REL::ID ImageSpaceFinishApply{ 892608, 2316616, 2316616 };
    inline constexpr REL::ID UpdateBehaviorGraph{ 89546, 2260426, 2260426 };
    inline constexpr REL::ID InspectAnimationGraph{ 1045601, 2258412, 2258412 };
    inline constexpr REL::ID UpdateMaterialSequence{ 346159, 2214393, 2214393 };
    inline constexpr REL::ID AnimationGraphVariableSlot{ 380915, 2256829, 2256829 };
    inline constexpr REL::ID UpdateAnimationBlenderSync{ 904, 2261324, 2261324 };
    inline constexpr REL::ID GetAnimationNodeClone{ 326555, 2260454, 2260454 };
    inline constexpr REL::ID GetCurrentActorValue{ 1375799, 2230980, 2230980 };
    inline constexpr REL::ID GetPermanentActorValue{ 830312, 2230981, 2230981 };
    // GamePlayFormulas::GetRequiredExperiencePoints(level): 1.10.163 0x664B30, NG 1.10.984 0x67B070, AE 1.11.240 0x6CECC0.
    inline constexpr REL::ID GetRequiredExperiencePoints{ 242078, 2209075, 2209075 };
    // CombatFormulas::CalcWeaponAnimationSpeed(actor, weapon, equipIndex): 1.10.163 0x65FA90, NG 1.10.984 0x677530, AE 1.11.240 0x6CB180.
    inline constexpr REL::ID CalcWeaponAnimationSpeed{ 700855, 2209006, 2209006 };
    // TESObjectBOOK::Read: 1.10.163 0x336EB0, AE 1.11.240 0x465930.
    inline constexpr REL::ID BookRead{ 1387925, 2198606, 2198606 };
    // RadioManager::RegisterRadioTransmitter(TESObjectREFR&, questID, TESObjectREFR* repeatOf) / ::Unregister...(ref,
    // questID): 1.10.163 0xCC10C0 / 0xCC10D0, AE 1.11.240 0xBD9F50 / 0xBD9F60.
    inline constexpr REL::ID RegisterRadioTransmitter{ 697496, 2227662, 2227662 };
    inline constexpr REL::ID UnregisterRadioTransmitter{ 1135710, 2227663, 2227663 };
    // TESReactionForm::SetFightReaction(form, reaction): 1.10.163 0x165BE0, AE 1.11.240 0x31EDF0.
    inline constexpr REL::ID ReactionFormSetFightReaction{ 339716, 2193378, 2193378 };
    // PlayerCharacter::UpdateAnimation(float): 1.10.163 0xEA5AB0, NG 1.10.984 0xCDBDA0, AE 1.11.240 0xD61DD0.
    inline constexpr REL::ID PlayerUpdateAnimation{ 740864, 2233005, 2233005 };
    // PlayerCharacter::FindActorsToDisplayOnTheHUD(): 1.10.163 0xEFBED0, NG 1.10.984 0xD1B920, AE 1.11.240 0xDA1960.
    inline constexpr REL::ID FindActorsToDisplayOnTheHUD{ 1095403, 2233931, 2233931 };
    // HUDMarkerUtils::GetHostileEnemyMaxDistance(): 1.10.163 0xA3BDB0, NG 1.10.984 0x97C9B0, AE 1.11.240 0x9D0460.
    inline constexpr REL::ID HostileCompassDistance{ 1475119, 2220612, 2220612 };
    // Explosion* Explosion::SpawnExplosion(SpawnExplosionData&): 1.10.163 0xFAB970, AE 1.11.240 0xE25970.
    inline constexpr REL::ID SpawnExplosion{ 1013178, 2236642, 2236642 };
    // BGSQuestObjective::SetState(QUEST_OBJECTIVE_STATE): 1.10.163 0x577840, NG 1.10.984 0x5D5ED0, AE 1.11.240 0x629BC0.
    inline constexpr REL::ID ObjectiveSetState{ 140278, 2206662, 2206662 };
    // TESQuest::EnsureQuestStarted(bool& delayed, bool immediate): 1.10.163 0x5D70C0, NG 1.10.984 0x617770, AE 1.11.240 0x66B440.
    inline constexpr REL::ID EnsureQuestStarted{ 966433, 2207742, 2207742 };
}
