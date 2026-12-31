ScriptName B21_LotW_PerkChoices Extends Perk Hidden Const
{The activate choices of the converted FO3/FNV perks. BACUP names one function per perk as that perk's entry fragment,
so the names are its contract.}

Function Cannibal(ObjectReference akTargetRef, Actor akActor)
    Devour(akTargetRef, akActor, 25.0, 25.0)
    akActor.DamageValue(Fallout4ActorValue(0x0002E1), 2.0)
    CountCorpse()
    ; MeatOfChampionsPerk, MeatOfChampionsEffect
    If akActor.HasPerk(Game.GetFormFromFile(0x164AFB, "FNV.esm") as Perk)
        (Game.GetFormFromFile(0x164AFD, "FNV.esm") as Spell).Cast(akActor, akActor)
    EndIf
EndFunction

Function GhastlyScavenger(ObjectReference akTargetRef, Actor akActor)
    Devour(akTargetRef, akActor, 50.0, 50.0)
    akActor.DamageValue(Fallout4ActorValue(0x0002E1), 5.0)
    CountCorpse()
EndFunction

Function TribalWisdom(ObjectReference akTargetRef, Actor akActor)
    Devour(akTargetRef, akActor, 12.0, 12.0)
EndFunction

Function DineAndDash(ObjectReference akTargetRef, Actor akActor)
    akActor.StartCannibal(akTargetRef as Actor)
    ; NVCannibalFood
    akActor.AddItem(Game.GetFormFromFile(0x15EACF, "FNV.esm"), 1)
    CountCorpse()
EndFunction

Function MisterSandman(ObjectReference akTargetRef, Actor akActor)
    Actor victim = akTargetRef as Actor
    akActor.StartVampireFeed(victim)
    ; The kill lands with the animation, as Fallout4.esm's Mister Sandman times it.
    Utility.Wait(3.0)
    victim.Kill(akActor)
    Game.RewardPlayerXP(50)
    Fusion:Geck.ModPCMiscStat("Sandman Kills", 1)
EndFunction

Function Deactivate(ObjectReference akTargetRef, Actor akActor)
    (akTargetRef as Actor).SetUnconscious(True)
    Game.RewardPlayerXP(10)
    Fusion:Geck.ModPCMiscStat("Robots Disabled", 1)
EndFunction

Function Devour(ObjectReference akTargetRef, Actor akActor, Float afHealth, Float afHunger)
    akActor.StartCannibal(akTargetRef as Actor)
    akActor.RestoreValue(Game.GetHealthAV(), afHealth)
    ; HC_Manager
    Hardcore:HC_ManagerScript survival = Game.GetFormFromFile(0x00080E, "Fallout4.esm") as Hardcore:HC_ManagerScript
    If survival.IsGlobalTrue(survival.HC_Rule_SustenanceEffects)
        ; Half, as SurvivalFoodRules.h scales the hunger of converted food.
        survival.ModFoodPoolAndUpdateHungerEffects(afHunger * 0.5, IsEatingCorpse = true)
    EndIf
EndFunction

Function CountCorpse()
    FusionFramework:Karma.Reward(-1.0)
    Fusion:Geck.ModPCMiscStat("Corpses Eaten", 1)
EndFunction

ActorValue Function Fallout4ActorValue(Int aiFormID)
    Return Game.GetFormFromFile(aiFormID, "Fallout4.esm") as ActorValue
EndFunction
