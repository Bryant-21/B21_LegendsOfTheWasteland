Scriptname B21_LotW_TalkResumeInfo extends TopicInfo
{On a converted FO3/FNV talk scene's player line: where the speaker's next talk resumes. The Goodbye of a list the source game gave no Goodbye keeps that list (Node) and its quest's stage, which the speaker's resume greeting waits on; an answer of the list sets Node 0.}

GlobalVariable Property Resume Auto Const Mandatory
Int Property Node Auto Const
GlobalVariable Property ResumeStage Auto Const
Quest Property StageOf Auto Const

Event OnBegin(ObjectReference akSpeakerRef, bool abHasBeenSaid)
	If StageOf
		ResumeStage.SetValue(StageOf.GetStage())
	EndIf
	Resume.SetValue(Node)
EndEvent
