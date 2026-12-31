Scriptname B21_LotW_Companion extends Actor
{On a converted FO3/FNV companion (an NPC whose GECK script has the follower variables waiting and isfollowingdefault):
BACUP attaches it with the converted script that holds those variables, and maps GECK SetPlayerTeammate to
B21_LotW_Companions.SetPlayerTeammate.}

B21_LotW_Companions Property Companions Auto Const Mandatory
; A dog (FO3 Dogmeat, FNV Rex): follows in the dog alias, beside the humanoid companion, as FO3 and FNV allow.
Bool Property IsDog Auto Const
; The converted GECK script on this actor that holds waiting / isfollowingshort / isfollowinglong / followerswitchaggressive.
String Property SourceScript Auto Const
; Which optional follow-distance variables that script declares (reading a missing one logs an error).
Bool Property HasShort Auto Const
Bool Property HasLong Auto Const

Event OnDeath(Actor akKiller)
	Companions.SetFollower(Self, False)
EndEvent

; A GECK follower variable of the converted script; -1 when the script or variable is missing.
Int Function GetVar(String asName)
	ScriptObject source = CastAs(SourceScript)
	If !source
		Return -1
	EndIf
	Var value = source.GetPropertyValue(asName)
	If !(value is Int || value is Float || value is Bool)
		Return -1
	EndIf
	Return value as Int
EndFunction

Function SetVar(String asName, Int aiValue)
	ScriptObject source = CastAs(SourceScript)
	If source
		source.SetPropertyValue(asName, aiValue)
	EndIf
EndFunction
