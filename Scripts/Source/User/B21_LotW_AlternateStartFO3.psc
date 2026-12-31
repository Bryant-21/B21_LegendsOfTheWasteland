ScriptName B21_LotW_AlternateStartFO3 Extends FusionFramework:SourceGameStartQuest
{legends.fo3: Fallout 3's own opening. Fallout 3's intro replaces Fallout 4's (src/AlternateStart.cpp), the Lone
Wanderer is born (CG00) and grows up in Vault 101 through "Escape!" (CG04); leaving the vault (CG04 stage 200) hands
over to Fallout 4. BACUP converts Fallout3.esm to FO3.esm, which masters FNV.esm: Fallout3.esm records keep their
FormIDs, DLC records get new ones.}

String Function StartId()
    Return "legends.fo3"
EndFunction

String Function ConvertedPlugin()
    Return "FO3.esm"
EndFunction

ObjectReference Function StartMarker()
    ; CG00PlayerStartMarker in the Vault 101 clinic, where CG00 stage 0 puts the newborn.
    Return SourceForm(0x039562, "CG00PlayerStartMarker") as ObjectReference
EndFunction

Function StartOpening()
    StopFNVIntro()
    SetFallout3Date()
    Quest birth = FindQuest("CG00")
    If birth != None
        RegisterForRemoteEvent(birth, "OnStageSet")
        RegisterForRemoteEvent(FindQuest("CG03"), "OnStageSet")
        ; Where the newborn's own camera clips (CG00PlayerSection00-05) hold the view.
        FusionFramework:AlternateStart.LowerView(40.0)
        birth.SetStage(0)
    EndIf
EndFunction

; The birth ends at CG00 stage 100.
Function OnOpeningStage(Quest akQuest, Int aiStage)
    If aiStage == 100 && akQuest == FindQuest("CG00")
        UnregisterForRemoteEvent(akQuest, "OnStageSet")
        FusionFramework:AlternateStart.LowerView(0.0)
    ElseIf (aiStage == 8 || aiStage == 62) && akQuest == FindQuest("CG00")
        ; The same clips look up at the parents; the looks menu before 62 levels the view.
        Actor player = Game.GetPlayer()
        player.SetAngle(-38.0, 0.0, player.GetAngleZ())
    ElseIf aiStage == 80 && !BirthLooksUsed && akQuest == FindQuest("CG00")
        ; Dad's next line has ended, and an open looks menu holds it back: another mod's menu kept the player from it.
        Log("the looks menu of the birth was not used; asking again")
        Game.ShowRaceMenu()
    ElseIf (aiStage == 45 || aiStage == 80) && akQuest == FindQuest("CG03")
        ; The G.O.A.T. is handed in (80) or Mr. Brotch lets the Wanderer skip it (45): Fallout 3 asks the tag skills.
        UnregisterForRemoteEvent(akQuest, "OnStageSet")
        RunCharacterStep()
    EndIf
EndFunction

ObjectReference[] LooksWalls
Float BirthLooksOpenedAt = 0.0
Bool BirthLooksUsed = False

; The parents and Doctor Li stand around the newborn, in front of the looks menu's camera. Only CG00 stage 60 opens the
; menu: a LooksMenu event from Fallout 4's mirror, closed by the takeover, would wall the newborn in for the whole birth.
Function OnOpeningMenu(String asMenuName, Bool abOpening)
    Quest birth = FindQuest("CG00")
    If asMenuName == "LooksMenu" && (LooksWalls != None || (birth.IsRunning() && birth.GetStageDone(60)))
        If abOpening
            BirthLooksOpenedAt = Utility.GetCurrentRealTime()
        Else
            BirthLooksUsed = Utility.GetCurrentRealTime() - BirthLooksOpenedAt >= 2.0
        EndIf
        ShowBirthScene(!abOpening)
    EndIf
    Parent.OnOpeningMenu(asMenuName, abOpening)
EndFunction

Function ShowBirthScene(Bool abShow)
    Float alpha = abShow as Float
    ShowActor(0x0290A7, "CG00DadREF", alpha)
    ShowActor(0x05EDE0, "CG00MomREF", alpha)
    ShowActor(0x0290A5, "CG00DoctorLiREF", alpha)
    If abShow
        Int i = 0
        While LooksWalls != None && i < LooksWalls.Length
            ; Delete alone leaves a reference in the player's cell standing.
            LooksWalls[i].Disable()
            LooksWalls[i].Delete()
            i += 1
        EndWhile
        LooksWalls = None
        If !FindQuest("CG00").GetStageDone(100)
            BirthView().Apply()
        EndIf
    ElseIf LooksWalls == None
        LooksWalls = new ObjectReference[0]
        AddLooksWall(0.0, 200.0)
        AddLooksWall(0.0, -200.0)
        AddLooksWall(200.0, 0.0)
        AddLooksWall(-200.0, 0.0)
        ; A key and a fill light in front of the face, as Fallout 4 has at its own mirror.
        AddLooksLight(130.0, 70.0, 150.0)
        AddLooksLight(150.0, -110.0, 125.0)
        BirthView().Remove()
    EndIf
EndFunction

; The newborn's dim view, on screen from the start of CG00 to its stage 100. No lamp is bright enough to show a face through it.
ImageSpaceModifier Function BirthView()
    Return SourceForm(0x035A20, "CG00BirthBaseISFX") as ImageSpaceModifier
EndFunction

Function AddLooksLight(Float afForward, Float afRight, Float afUp)
    Actor player = Game.GetPlayer()
    Float facing = player.GetAngleZ()
    ObjectReference lamp = player.PlaceAtMe(Game.GetFormFromFile(0x10C56B, "Fallout4.esm"), 1, False, True, False)
    lamp.SetPosition(player.GetPositionX() + Math.Sin(facing) * afForward + Math.Cos(facing) * afRight, \
        player.GetPositionY() + Math.Cos(facing) * afForward - Math.Sin(facing) * afRight, player.GetPositionZ() + afUp)
    lamp.Enable()
    LooksWalls.Add(lamp)
EndFunction

Function ShowActor(Int aiFormID, String asName, Float afAlpha)
    Actor member = SourceForm(aiFormID, asName) as Actor
    If member != None
        member.SetAlpha(afAlpha)
    EndIf
EndFunction

; BlackPlane lies flat and shows one side only: one for each side.
Function AddLooksWall(Float afX, Float afY)
    Actor player = Game.GetPlayer()
    Form plane = Game.GetFormFromFile(0x1F1A76, "Fallout4.esm")
    Float turn = 90.0
    While turn < 360.0
        ObjectReference wall = player.PlaceAtMe(plane, 1, False, True, False)
        wall.SetPosition(player.GetPositionX() + afX, player.GetPositionY() + afY, player.GetPositionZ() + 100.0)
        If afX == 0.0
            wall.SetAngle(turn, 0.0, 0.0)
        Else
            wall.SetAngle(0.0, turn, 0.0)
        EndIf
        wall.SetScale(2.0)
        wall.Enable()
        LooksWalls.Add(wall)
        turn += 180.0
    EndWhile
EndFunction

Quest Function OpeningEndQuest()
    Return FindQuest("CG04")
EndFunction

; Fallout 3's own "left Vault 101": XP, MS16, MQ01 at 10.
Int Function OpeningEndStage()
    Return 200
EndFunction

Function OnOpeningDone()
    PlaceWolfgangCaravan()
    ; shortcut: BACUP's ID for FO3_mod_PipboyModel_3000, kept by its ID ledger; re-check if the model stops appearing.
    B21_LotW_Script.WearPipBoyModel(SourceForm(0x015038, "Pip-Boy") as Armor, SourceForm(0xFD9D2D, "Pip-Boy model") as ObjectMod)
EndFunction

; FNV.esm is always loaded with FO3.esm (its master).
Quest Function FindFNVQuest(String asEditorID)
    Return Fusion:Form.FindQuest("FNV.esm", asEditorID) as Quest
EndFunction

; FNV's intro (FNV.esm, loaded as FO3.esm's master) is start-game enabled; left running it holds the player's controls.
Function StopFNVIntro()
    Quest fnvIntro = FindFNVQuest("VCG01")
    If fnvIntro != None && fnvIntro.IsRunning()
        fnvIntro.Stop()
        Log("VCG01 (FNV intro) stopped")
    EndIf
EndFunction

; CG00-CG03 are completed without running a stage: their stage 100 starts the next quest, which moves the player
; into Vault 101 and strips the inventory. CG04 is left for StartMainQuest. CGTutorial (FO3's and FNV's copies) only
; shows FO3/FNV control hints and has no wrap-up stage.
Function SkipTutorials()
    LeaveVault101AsEscaped()
    FinishTutorial(FindQuest("CG00"), "CG00 Birth")
    FinishTutorial(FindQuest("CG01"), "CG01 Baby Steps")
    FinishTutorial(FindQuest("CG02"), "CG02 Growing Up Fast")
    FinishTutorial(FindQuest("CG03"), "CG03 Future Imperfect")
    Quest escape = FindQuest("CG04")
    If escape != None && escape.IsRunning() && !escape.GetStageDone(200)
        escape.Stop()
    EndIf
    PlaceWolfgangCaravan()
    FinishTutorial(FindQuest("CGTutorial"), "CGTutorial (FO3)")
    FinishTutorial(FindFNVQuest("CGTutorial"), "CGTutorial (FNV)")
    FinishTutorial(FindFNVQuest("VCG01Test"), "VCG01Test")
    StopFNVIntro()
EndFunction

; What CG04's stages leave in Vault 101, which MS16 revisits: the hidden planes swapped (CG04 stage 200), the exit and
; atrium doors unlocked (stage 145), and the inner door's control pod done (mode 3), since pressing it at mode 0 sets
; CG04 stage 140 again.
Function LeaveVault101AsEscaped()
    ObjectReference plane = SourceForm(0x0BB63A, "CG02HiddenPlaneREF") as ObjectReference
    If plane != None
        plane.Enable()
    EndIf
    plane = SourceForm(0x0BB63C, "CG04HiddenPlaneREF") as ObjectReference
    If plane != None
        plane.Disable()
    EndIf
    UnlockSourceRef(0x024657, "Vault101ExitDoor")
    UnlockSourceRef(0x05398D, "CG04Vault101AtriumToEntrance")
    ObjectReference pod = SourceForm(0x02987D, "CG04ControlPanelVault01REF") as ObjectReference
    If pod != None
        pod.CastAs("FO3_S_029342").SetPropertyValue("mode", 3)
    EndIf
EndFunction

Function UnlockSourceRef(Int aiFormID, String asName)
    ObjectReference locked = SourceForm(aiFormID, asName) as ObjectReference
    If locked != None
        locked.Lock(False)
    EndIf
EndFunction

; CG04 stage 200 is Fallout 3's own "left Vault 101": XP, MS16 (which only starts once CG04 is past 200), MQ01 at 10,
; the end of the vault-escape packages. MQ01 is also set directly, in case SkipTutorials stops CG04 before its stage runs.
Function StartMainQuest()
    SetStageOnce(FindQuest("CG04"), "CG04 Escape!", 200)
    SetStageOnce(FindQuest("MQ01"), "MQ01 Following in His Footsteps", 10)
    LeaveVault101()
EndFunction

; What Vault 101's exit trigger (SCPT 02147D) does the first time the player walks out, which no start passes through:
; the Enclave radio, which every FO3 DLC intro quest (Anchorage, The Pitt, Point Lookout, Zeta) waits for, and the
; Springvale eyebot.
Function LeaveVault101()
    EnableSourceRef(0x02248E, "RadioEnclaveREF")
    EnableSourceRef(0x02F006, "SpringvaleEyebotREF")
EndFunction

Function EnableSourceRef(Int aiFormID, String asName)
    ObjectReference target = SourceForm(aiFormID, asName) as ObjectReference
    If target != None && target.IsDisabled()
        target.Enable()
        Log(asName + " enabled")
    EndIf
EndFunction

; Fallout 3's clock, which no stage of the opening sets: 6 am on 17 August 2277 (GameMonth counts from 0).
Function SetFallout3Date()
    (Game.GetFormFromFile(0x000035, "Fallout4.esm") as GlobalVariable).SetValue(2277.0)
    (Game.GetFormFromFile(0x000036, "Fallout4.esm") as GlobalVariable).SetValue(7.0)
    (Game.GetFormFromFile(0x000037, "Fallout4.esm") as GlobalVariable).SetValue(17.0)
    (Game.GetFormFromFile(0x000038, "Fallout4.esm") as GlobalVariable).SetValue(6.0)
EndFunction

; In Fallout 3 Crazy Wolfgang's caravan is outside Megaton when the Lone Wanderer first gets there: the opening's hours
; carry it there from Canterbury Commons, where it is placed, along CaravanTravelPatrol (068EB8). No start passes those
; hours, so the caravan goes to MegatonTraderPostMarker (063BFE) in its placed formation and his patrol restarts there
; (BACUP writes FO3 patrols with Start At Nearest). From SkipTutorials, which runs once per save whether or not this
; start is taken: a save that never had FO3.esm also starts with the caravan at Canterbury Commons. Not keyed on CG04,
; which B21_LotW_ExistingSaveMainQuest may set to 200 at the same time.
Function PlaceWolfgangCaravan()
    ObjectReference post = SourceForm(0x063BFE, "MegatonTraderPostMarker") as ObjectReference
    If post == None
        Return
    EndIf
    Actor wolfgang = MoveToPost(0x063C07, "CrazyWolfgangREF", post, -45.0, -12.0)
    MoveToPost(0x02D598, "CaravanWolfgangBrahminREF", post, -177.0, 18.0)
    MoveToPost(0x052BC2, "Wolfgang's caravan guard", post, 39.0, -45.0)
    If wolfgang != None
        wolfgang.EvaluatePackage(True)
    EndIf
EndFunction

Actor Function MoveToPost(Int aiFormID, String asName, ObjectReference akPost, Float afX, Float afY)
    Actor member = SourceForm(aiFormID, asName) as Actor
    If member != None
        member.MoveTo(akPost, afX, afY, 0.0)
    EndIf
    Return member
EndFunction

; Not taken (another start, or a save past the opening): once Fallout 4's start is over the framework calls this.
; Under either Legends start this game's main quest begins as well.
Function OnStartNotTaken()
    Parent.OnStartNotTaken()
    If FusionFramework:AlternateStart.IsSelected("legends.fnv") || FusionFramework:AlternateStart.IsSelected("legends.fo3")
        StartMainQuest()
    EndIf
EndFunction
