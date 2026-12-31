Scriptname B21_LotW_SpeechChallengeInfo extends TopicInfo
{On a converted FO3 speech challenge's player line: rolls the challenge before the speaker's response is picked.}

B21_LotW_SpeechChallenges Property Challenges Auto Const Mandatory
Int Property Difficulty Auto Const Mandatory

Event OnBegin(ObjectReference akSpeakerRef, bool abHasBeenSaid)
	Challenges.Attempt(Difficulty)
EndEvent
