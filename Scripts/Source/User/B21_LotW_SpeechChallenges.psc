Scriptname B21_LotW_SpeechChallenges extends Quest
{Fallout 3 speech challenges in BACUP-converted dialogue. BACUP writes this quest, the five chance globals (Very Easy to
Very Hard) that the challenge prompts show as [Speech <Global=...>%], and the Success global that the challenge's
success response requires. Each attempt rolls once, when the challenge's player line starts; a failed roll falls through
to the topic's next response (FO3's failure response) or to the speaker's SpeechChallengeFailure line.}

GlobalVariable[] Property Chances Auto Const Mandatory
GlobalVariable Property Success Auto Const Mandatory
Sound Property PassSound Auto Const

Event OnInit()
	RegisterForMenuOpenCloseEvent("DialogueMenu")
	RegisterForRemoteEvent(Game.GetPlayer(), "OnPlayerLoadGame")
	Update()
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
	Update()
EndEvent

; The prompts read the globals, so they are refreshed whenever a conversation opens.
Event OnMenuOpenCloseEvent(string asMenuName, bool abOpening)
	If abOpening
		Update()
	EndIf
EndEvent

Function Update()
	Int i = 0
	While i < Chances.Length
		Chances[i].SetValue(Chance(i + 1))
		i += 1
	EndWhile
EndFunction

; FO3: a Speech skill equal to the difficulty is 50%, each point above or below moves it 2 (fSpeechChallengeMultiplier),
; and 90% or more (fSpeechAutoSuccessThreshold) is a sure success. aiDifficulty is the INFO DNAM, 1 (Very Easy) to 5.
Int Function Chance(Int aiDifficulty)
	Int chance = 50 + 2 * ((SpeechSkill() as Int) - Requirement(aiDifficulty))
	If chance >= 90
		Return 100
	ElseIf chance < 0
		Return 0
	EndIf
	Return chance
EndFunction

; Fallout3.esm iSpeechChallengeDifficultyVeryEasy .. VeryHard.
Int Function Requirement(Int aiDifficulty)
	If aiDifficulty <= 1
		Return 10
	ElseIf aiDifficulty == 2
		Return 40
	ElseIf aiDifficulty == 3
		Return 55
	ElseIf aiDifficulty == 4
		Return 70
	EndIf
	Return 80
EndFunction

Float Function SpeechSkill()
	Actor player = Game.GetPlayer()
	ActorValue speech = B21_LotW_Skills.Speech()
	If speech
		Float value = player.GetValue(speech)
		If value > 0
			Return value
		EndIf
	EndIf
	; No Legends skills on this character: FO3's starting Speech (2 + 2 x Charisma + Luck / 2, rounded up).
	Return 2 + 2 * player.GetValue(Game.GetCharismaAV()) + Math.Ceiling(player.GetValue(Game.GetLuckAV()) / 2)
EndFunction

Function Attempt(Int aiDifficulty)
	Int chance = Chance(aiDifficulty)
	Bool passed = Utility.RandomInt(0, 99) < chance
	Success.SetValue(passed as Float)
	If passed
		If PassSound
			PassSound.Play(Game.GetPlayer())
		EndIf
		Debug.Notification("[Speech " + chance + "%] Succeeded")
	Else
		Debug.Notification("[Speech " + chance + "%] Failed")
	EndIf
EndFunction
