Scriptname B21_LotW_Companions extends Quest
{FO3/FNV companions on FO4's follower system. BACUP writes this quest (four extra follower aliases) into a converted plugin
and attaches B21_LotW_Companion to its companions; GECK SetPlayerTeammate lowers to SetPlayerTeammate below, and FNV's
AddPerk with its teammate flag to AddPerk.

A humanoid companion takes Followers' Companion slot (FollowersScript.SetCompanion: command mode, trade, stimpak, FO4
dismissal). FO3 and FNV also allow a dog or robot beside it, and FO4 one companion, so a dog, or a companion hired while
another converted one holds the slot, follows in this quest's ExtraFollower / ExtraDog alias instead. The converted
script's waiting variable stays the source of truth: dialogue that sets it makes the follower wait or follow, and FO4's
command-mode Stay / Follow writes it back. A follower further than CatchUpDistance from the player is moved to them.}

FollowersScript Property Followers Auto Const Mandatory
ReferenceAlias Property ExtraFollower Auto Const Mandatory
ReferenceAlias Property ExtraFollowerWait Auto Const Mandatory
ReferenceAlias Property ExtraDog Auto Const Mandatory
ReferenceAlias Property ExtraDogWait Auto Const Mandatory
Float Property CatchUpDistance = 4000.0 Auto Const

Int TimerSync = 1 Const
Float SyncInterval = 2.0 Const

B21_LotW_Companion[] Hired
; The waiting value last applied to each Hired follower (-1 before the first sync).
Int[] SyncedWaiting
; Perks FNV gives the player's teammates (AddPerk with the teammate flag, e.g. CompanionSuite); Hired followers carry them.
Perk[] TeammatePerks

Function SetPlayerTeammate(Actor akActor, Bool abTeammate) Global
	B21_LotW_Companion companion = akActor as B21_LotW_Companion
	If companion && companion.Companions
		companion.Companions.SetFollower(companion, abTeammate)
	Else
		akActor.SetPlayerTeammate(abTeammate)
	EndIf
EndFunction

; GECK AddPerk Perk [ForTeammates]: with the flag the perk goes to the player's teammates, not to akActor.
; shortcut: only converted companions (Hired) get teammate perks, not plain SetPlayerTeammate actors; extend if one needs it.
Function AddPerk(Actor akActor, Perk akPerk, Int aiTeammates) Global
	If aiTeammates == 0
		akActor.AddPerk(akPerk)
		Return
	EndIf
	AddTeammatePerkIn("FNV.esm", akPerk)
	AddTeammatePerkIn("FO3.esm", akPerk)
EndFunction

Function AddTeammatePerkIn(String asPlugin, Perk akPerk) Global
	B21_LotW_Companions companions = Fusion:Form.FindQuest(asPlugin, "B21_LotW_Companions") as B21_LotW_Companions
	If companions
		companions.AddTeammatePerk(akPerk)
	EndIf
EndFunction

Function AddTeammatePerk(Perk akPerk)
	If !TeammatePerks
		TeammatePerks = new Perk[0]
	EndIf
	If TeammatePerks.Find(akPerk) >= 0
		Return
	EndIf
	TeammatePerks.Add(akPerk)
	Int i = 0
	While Hired && i < Hired.Length
		Hired[i].AddPerk(akPerk)
		i += 1
	EndWhile
EndFunction

Function GiveTeammatePerks(Actor akActor, Bool abGive)
	Int i = 0
	While TeammatePerks && i < TeammatePerks.Length
		If abGive
			akActor.AddPerk(TeammatePerks[i])
		Else
			akActor.RemovePerk(TeammatePerks[i])
		EndIf
		i += 1
	EndWhile
EndFunction

Function SetFollower(B21_LotW_Companion akCompanion, Bool abOn)
	If !Hired
		Hired = new B21_LotW_Companion[0]
		SyncedWaiting = new Int[0]
	EndIf
	Int at = Hired.Find(akCompanion)
	If abOn
		Int waiting = akCompanion.GetVar("waiting")
		If at < 0
			Hired.Add(akCompanion)
			SyncedWaiting.Add(waiting)
			GiveTeammatePerks(akCompanion, True)
		EndIf
		Place(akCompanion, waiting == 1)
		StartTimer(SyncInterval, TimerSync)
	ElseIf at >= 0
		Hired.Remove(at)
		SyncedWaiting.Remove(at)
		Release(akCompanion)
		GiveTeammatePerks(akCompanion, False)
	EndIf
	akCompanion.EvaluatePackage()
EndFunction

Bool Function InCompanionSlot(Actor akActor)
	Return Followers.Companion.GetActorReference() == akActor
EndFunction

Bool Function InExtraAlias(Actor akActor)
	Return ExtraFollower.GetActorReference() == akActor || ExtraFollowerWait.GetActorReference() == akActor || ExtraDog.GetActorReference() == akActor || ExtraDogWait.GetActorReference() == akActor
EndFunction

; The Companion slot is free for akCompanion unless another hired converted companion holds it.
Bool Function CompanionSlotHeldByOther(Actor akCompanion)
	Actor holder = Followers.Companion.GetActorReference()
	Return holder && holder != akCompanion && Hired.Find(holder as B21_LotW_Companion) >= 0
EndFunction

Function Place(B21_LotW_Companion akCompanion, Bool abWaiting)
	If !InCompanionSlot(akCompanion) && !InExtraAlias(akCompanion) && !akCompanion.IsDog && ((akCompanion as Actor) as CompanionActorScript) && !CompanionSlotHeldByOther(akCompanion)
		Followers.SetCompanion(akCompanion)
	EndIf
	If InCompanionSlot(akCompanion)
		If abWaiting
			Followers.FollowerWait(akCompanion)
		Else
			Followers.FollowerFollow(akCompanion)
		EndIf
		Return
	EndIf
	ReferenceAlias follow = ExtraFollower
	ReferenceAlias wait = ExtraFollowerWait
	If akCompanion.IsDog
		follow = ExtraDog
		wait = ExtraDogWait
	EndIf
	ClearExtra(akCompanion)
	If abWaiting
		wait.ForceRefTo(akCompanion)
	Else
		follow.ForceRefTo(akCompanion)
	EndIf
	akCompanion.SetPlayerTeammate(True, True)
EndFunction

Function ClearExtra(Actor akActor)
	ReferenceAlias[] aliases = new ReferenceAlias[4]
	aliases[0] = ExtraFollower
	aliases[1] = ExtraFollowerWait
	aliases[2] = ExtraDog
	aliases[3] = ExtraDogWait
	Int i = 0
	While i < aliases.Length
		If aliases[i].GetActorReference() == akActor
			aliases[i].Clear()
		EndIf
		i += 1
	EndWhile
EndFunction

Function Release(B21_LotW_Companion akCompanion)
	If InCompanionSlot(akCompanion)
		Followers.DismissCompanion(akCompanion, False, True)
	EndIf
	ClearExtra(akCompanion)
	akCompanion.SetPlayerTeammate(False)
EndFunction

Bool Function WaitingInFo4(Actor akActor)
	Return akActor.GetValue(Game.GetCommonProperties().FollowerState) == Followers.iFollower_Com_Wait.GetValue()
EndFunction

; FO3/FNV follow distance (the wheel's / dialogue's isfollowingshort / isfollowinglong) as FO4's FollowerDistance.
Function SyncDistance(B21_LotW_Companion akCompanion)
	GlobalVariable distance = Followers.iFollower_Dist_Medium
	If akCompanion.HasLong && akCompanion.GetVar("isfollowinglong") == 1
		distance = Followers.iFollower_Dist_Far
	ElseIf akCompanion.HasShort && akCompanion.GetVar("isfollowingshort") == 1
		distance = Followers.iFollower_Dist_Near
	EndIf
	akCompanion.SetValue(Game.GetCommonProperties().FollowerDistance, distance.GetValue())
EndFunction

Event OnTimer(Int aiTimerID)
	If aiTimerID != TimerSync || !Hired
		Return
	EndIf
	Actor player = Game.GetPlayer()
	Int i = Hired.Length - 1
	While i >= 0
		B21_LotW_Companion follower = Hired[i]
		If !follower || follower.IsDead()
			Hired.Remove(i)
			SyncedWaiting.Remove(i)
		Else
			Int waiting = follower.GetVar("waiting")
			If waiting >= 0 && waiting != SyncedWaiting[i]
				; dialogue or a converted script changed it
				SyncedWaiting[i] = waiting
				Place(follower, waiting == 1)
				follower.EvaluatePackage()
			ElseIf InCompanionSlot(follower) && WaitingInFo4(follower) != (SyncedWaiting[i] == 1)
				; command mode Stay / Follow
				SyncedWaiting[i] = WaitingInFo4(follower) as Int
				follower.SetVar("waiting", SyncedWaiting[i])
			ElseIf !InCompanionSlot(follower) && !InExtraAlias(follower)
				; Followers dismissed it for another companion; FO3/FNV still count it hired
				Place(follower, SyncedWaiting[i] == 1)
				follower.EvaluatePackage()
			EndIf
			SyncDistance(follower)
			If SyncedWaiting[i] != 1 && !follower.IsInCombat() && !player.IsInCombat() && follower.GetDistance(player) > CatchUpDistance
				follower.MoveTo(player)
			EndIf
		EndIf
		i -= 1
	EndWhile
	If Hired.Length > 0
		StartTimer(SyncInterval, TimerSync)
	EndIf
EndEvent
