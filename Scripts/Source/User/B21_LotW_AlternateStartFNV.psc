ScriptName B21_LotW_AlternateStartFNV Extends FusionFramework:SourceGameStartQuest
{legends.fnv: New Vegas' own opening. The FNV intro plays (VCG00 stage 0), the Courier wakes in Doc Mitchell's house
and plays "Ain't That a Kick in the Head" (VCG01); Doc's farewell (VCG01 stage 200) hands over to Fallout 4.
BACUP converts FalloutNV.esm to FNV.esm (Fallout 3 is the separate FO3.esm); FalloutNV.esm records keep their
FormIDs there, DLC records get new ones, so only base-game FormIDs are hardcoded here.}

String Function StartId()
    Return "legends.fnv"
EndFunction

String Function ConvertedPlugin()
    Return "FNV.esm"
EndFunction

ObjectReference Function StartMarker()
    ; VCG01PlayerStartMarkerREF in Doc Mitchell's house, where VCG00 stage 0 puts the Courier.
    Return SourceForm(0x103E6B, "VCG01PlayerStartMarkerREF") as ObjectReference
EndFunction

; Stage 0 plays the FNV intro itself, so the framework skips Fallout 4's (src/AlternateStart.cpp).
Function StartOpening()
    Quest opening = FindQuest("VCG00")
    If opening != None
        FusionFramework:AlternateStart.LowerView(45.0)
        opening.SetStage(0)
    EndIf
EndFunction

; Stage 50 drops the bed package: the Courier stands up.
Function OnOpeningStage(Quest akQuest, Int aiStage)
    If akQuest == OpeningEndQuest() && aiStage == 50
        FusionFramework:AlternateStart.LowerView(0.0)
    ElseIf akQuest == OpeningEndQuest() && aiStage == 90
        ; Doc's tag-skill form; the step also takes the traits of his second form (stage 102).
        RunCharacterStep()
    ElseIf akQuest == OpeningEndQuest() && aiStage == 115
        ; Doc's farewell conversation at the door.
        RegisterForPlayerTeleport()
    EndIf
EndFunction

; Doc's last line (INFO 1057E7) sets VGenericTimer's nEvent to 3 and starts it; event 3 sets VCG01 200 and VCG02 5.
; Converted, VGenericTimer runs without ever firing it (VCG01 stays at 115), so walking out of Doc Mitchell's house
; ends the farewell: stage 200 hands over and swaps the Pip-Boy.
Event OnPlayerTeleport()
    If Game.GetPlayer().GetParentCell() == StartMarker().GetParentCell()
        Return
    EndIf
    UnregisterForPlayerTeleport()
    If !OpeningEndQuest().GetStageDone(200)
        SetStageOnce(OpeningEndQuest(), "VCG01 Ain't That a Kick in the Head", 200)
        SetStageOnce(FindQuest("VCG02"), "VCG02 Back in the Saddle", 5)
    EndIf
EndEvent

Quest Function OpeningEndQuest()
    Return FindQuest("VCG01")
EndFunction

; Doc's farewell: VMQ01 starts at 10, VCG02 at 5.
Int Function OpeningEndStage()
    Return 200
EndFunction

; Stage 200's fragment starts VCG04 just before it sets VMQ01 to 10; the popup is ended once it has.
Function OnOpeningDone()
    Quest mainQuest = FindQuest("VMQ01")
    Int polls = 0
    While mainQuest != None && !mainQuest.GetStageDone(10) && polls < 50
        Utility.Wait(0.1)
        polls += 1
    EndWhile
    EndRevisionPopup()
    ReleaseHeldQuests()
    ; shortcut: BACUP's ID for FNV_mod_PipboyModel_3000, kept by its ID ledger; re-check if the model stops appearing.
    B21_LotW_Script.WearPipBoyModel(SourceForm(0x015038, "Pip-Boy") as Armor, SourceForm(0xFCB45D, "Pip-Boy model") as ObjectMod)
EndFunction

Function SkipTutorials()
    ; VCG00 (the opening) ends by handing over to VCG01, so no stage of it runs.
    FinishTutorial(FindQuest("VCG00"), "VCG00 opening")
    ClearOpeningScene()
    PassVigorTest()
    FinishTutorial(FindQuest("VCG01"), "VCG01 Ain't That a Kick in the Head")
    EndRevisionPopup()
    FinishTutorial(FindQuest("VCG01Test"), "VCG01Test")
    ; VCG02 100 and VCG03 255 fail the quests and every other stage is a tutorial step; their lasting effects are in
    ; ReleaseGoodsprings.
    FinishTutorial(FindQuest("VCG02"), "VCG02 Back in the Saddle")
    FinishTutorial(FindQuest("VCG03"), "VCG03 By a Campfire on the Trail")
    ; CGTutorial only shows FNV control hints (VCG01 and VCG02 start it).
    FinishTutorial(FindQuest("CGTutorial"), "CGTutorial")
    ReleaseGoodsprings()
EndFunction

; VCG00's cemetery scene starts enabled (McMurphy, Jessup, and the enabler of the intro lights and Victor's shovel);
; VCG00 stages 0 and 100 switch it off.
Function ClearOpeningScene()
    DisableSourceRef(0x101C9E, "McMurphyREF")
    DisableSourceRef(0x101C9F, "JessupREF")
    DisableSourceRef(0x10B3A8, "VCG00PropEnabler")
EndFunction

; The vigor tester's trigger in Doc Mitchell's house (SCPT 104C02) sets VCG01 stage 60 while it is not done, which
; would restart the finished VCG01: Doc's tutorial packages, and his farewell line with the start kit again. The
; trigger is disabled rather than stage 60 set: stage 60 has Doc say VCG01Intro, and on a save where he never spoke its
; first line, "You're awake" (INFO 104BEE), sets stage 5 and VCG01 plays the wake-up on whatever save was loaded. The
; tester ends broken (stage 65), and Doc knows the Courier has been out (the interior door sets PlayerLeft, SCPT 107231).
Function PassVigorTest()
    DisableSourceRef(0x104C16, "VCG01VigorTesterTrigger")
    ObjectReference tester = SourceForm(0x104C13, "VCG01VigorTesterREF") as ObjectReference
    If tester != None
        tester.SetDestroyed(True)
    EndIf
    ObjectReference doc = SourceForm(0x104C0F, "DocMitchellREF") as ObjectReference
    If doc != None
        doc.CastAs("FNV_S_107230").SetPropertyValue("PlayerLeft", 1)
    EndIf
EndFunction

; VCG04's "Before you venture deeper" popup resets SPECIAL and skills, wiping Fallout 4's character menus. Done = 1 keeps
; its timer inert even though a stopped converted quest's timers keep firing.
Function EndRevisionPopup()
    Quest revision = FindQuest("VCG04")
    If revision == None
        Return
    EndIf
    revision.CastAs("FNV_S_11649F").SetPropertyValue("Done", 1)
    If revision.IsRunning()
        revision.Stop()
    EndIf
EndFunction

; What Sunny's last tutorial line (VCG02LastObjective, INFO 15F8B6) does: Trudy, Joe Cobb, his trigger and the
; Geckoman start disabled, and Ringo's gas station is locked, until it plays. Without it Ghost Town Gunfight cannot start.
Function ReleaseGoodsprings()
    EnableSourceRef(0x104C6D, "TrudyRef")
    EnableSourceRef(0x104C68, "GSJoeCobbRef")
    EnableSourceRef(0x10521E, "GSJoeCobbTriggerRef")
    EnableSourceRef(0x157C8F, "VESGSGeckomanNPC")
    ObjectReference gasStationDoor = SourceForm(0x109040, "GSGasStationDoorRef") as ObjectReference
    If gasStationDoor != None
        gasStationDoor.Lock(False)
    EndIf
    Quest goodsprings = FindQuest("VFreeformGoodsprings")
    If goodsprings != None
        goodsprings.CastAs("FNV_S_104C65").SetPropertyValue("bEnableTrudyDone", 1)
        ; Her first greeting sets it (INFO 104E7E); while 0 her force-greet package (105CC7) keeps her waiting.
        goodsprings.CastAs("FNV_S_104C65").SetPropertyValue("bMetSunny", 1)
    EndIf
    MarkSunnyLinesSaid()
    SideWithVictor()
    Actor sunny = SourceForm(0x104E85, "SunnyREF") as Actor
    If sunny != None
        sunny.EvaluatePackage()
    EndIf
    StartVictorPatrol(goodsprings)
EndFunction

; Sunny's say-once lines are stages of BACUP's talk quest for her: 10 talked to the player, 104 her first greeting, 115
; "Doc Mitchell said you could teach me", whose response (10A1E4) starts VCG02 again. Those stages run nothing.
; shortcut: BACUP numbers said stages from 100 in its reading order; re-check 104 and 115 if that order changes.
Function MarkSunnyLinesSaid()
    Quest talk = FindQuest("FNV_FNV_Dlg_GSSunnySmiles")
    If talk == None
        Log("FNV_FNV_Dlg_GSSunnySmiles is not in " + ConvertedPlugin() + "; Sunny's tutorial line stays")
        Return
    EndIf
    talk.SetStage(10)
    talk.SetStage(104)
    talk.SetStage(115)
EndFunction

; VCG02 stage 10: Sunny and Goodsprings side with Victor (factions carry no default relation).
Function SideWithVictor()
    Faction victor = SourceForm(0x11CD0D, "VVictorFaction") as Faction
    Faction sunny = SourceForm(0x1691EA, "SunnySmilesFaction") as Faction
    Faction goodsprings = SourceForm(0x104C6E, "GoodspringsFaction") as Faction
    If victor == None || sunny == None || goodsprings == None
        Return
    EndIf
    sunny.SetAlly(victor, True, True)
    goodsprings.SetAlly(victor, True, True)
EndFunction

; Victor's only moving package, VGSVictorCircuitPatrol (16ADDC), waits for bVictorPatrol, which only the trigger
; outside Doc Mitchell's house (SCPT 11E65E) sets, together with this move. Without it he stands at his shack. Here,
; not in LeaveDocMitchellHouse: StartMainQuest also runs on saves past the opening, where he may have moved on.
Function StartVictorPatrol(Quest akGoodsprings)
    Actor victor = SourceForm(0x1073E8, "GSVictorRef") as Actor
    ObjectReference circuitStart = SourceForm(0x16ADC5, "GSVictorCircuitStartMarkerREF") as ObjectReference
    If akGoodsprings == None || victor == None || circuitStart == None
        Return
    EndIf
    victor.MoveTo(circuitStart)
    akGoodsprings.CastAs("FNV_S_104C65").SetPropertyValue("bVictorPatrol", 1)
    victor.EvaluatePackage()
EndFunction

Function EnableSourceRef(Int aiFormID, String asName)
    ObjectReference target = SourceForm(aiFormID, asName) as ObjectReference
    If target != None
        target.Enable()
        Actor npc = target as Actor
        If npc != None
            npc.EvaluatePackage()
        EndIf
    EndIf
EndFunction

Function DisableSourceRef(Int aiFormID, String asName)
    ObjectReference target = SourceForm(aiFormID, asName) as ObjectReference
    If target != None
        target.Disable()
    EndIf
EndFunction

; VCG01 stage 200 sets VMQ01 to 10.
Function StartMainQuest()
    SetStageOnce(FindQuest("VMQ01"), "VMQ01 They Went That-a-Way", 10)
    LeaveDocMitchellHouse()
EndFunction

; What the trigger outside Doc Mitchell's house (SCPT 11E65E) does the first time the player walks out, which no start
; passes through: Radio New Vegas and Black Mountain Radio stay disabled, and silent, until then.
Function LeaveDocMitchellHouse()
    EnableSourceRef(0x14DF03, "RNVTARef")
    EnableSourceRef(0x0E6188, "RadioBlackMountainTAREF")
EndFunction

; Not taken (another start, or a save past the opening): once Fallout 4's start is over the framework calls this.
; Under either Legends start this game's main quest begins as well.
Function OnStartNotTaken()
    Parent.OnStartNotTaken()
    ReleaseHeldQuests()
    If FusionFramework:AlternateStart.IsSelected("legends.fnv") || FusionFramework:AlternateStart.IsSelected("legends.fo3")
        StartMainQuest()
    EndIf
EndFunction

; The DLC intros wait for "not in Doc Mitchell's house" or Radio New Vegas, which New Vegas only reaches by leaving the
; house: a new game here begins in Fallout 4's bathroom, and a Fallout 3 game never enters the house. The Courier's
; Stash packs hand over their items on the first tick, so they wait too: a Fallout 3 opening would get them.
Event OnQuestInit()
    Parent.OnQuestInit()
    If !IsMQ101PastBathroom()
        String[] names = HeldQuests()
        Int i = 0
        While i < names.Length
            Quest held = FindQuest(names[i])
            If held != None && held.IsRunning()
                held.Stop()
            EndIf
            i += 1
        EndWhile
    EndIf
EndEvent

String[] Function HeldQuests()
    String[] names = new String[9]
    Int i = 0
    While i < 5
        names[i] = "NVDLC0" + (i + 1) + "MQ00"
        i += 1
    EndWhile
    names[5] = "VPreorderCaravan"
    names[6] = "VPreorderClassic"
    names[7] = "VPreorderMercenary"
    names[8] = "VPreorderTribal"
    Return names
EndFunction

Function ReleaseHeldQuests()
    String[] names = HeldQuests()
    Int i = 0
    While i < names.Length
        Quest held = FindQuest(names[i])
        If held != None && !held.IsRunning() && !held.IsCompleted()
            held.Start()
        EndIf
        i += 1
    EndWhile
EndFunction
