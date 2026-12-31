ScriptName B21_LotW_ExistingSaveMainQuest Extends Quest
{Runs once per save. A save already past Fallout 4's opening gets both games' main quests when either Legends start is selected, without moving the
player or changing the clock. A new game is left to the start's own flow.}

Event OnQuestInit()
    Quest mq101 = Game.GetFormFromFile(0x01ED86, "Fallout4.esm") as Quest
    If mq101.IsCompleted() || mq101.GetStageDone(10) || mq101.GetStageDone(1000)
        If FusionFramework:AlternateStart.IsSelected("legends.fnv") || FusionFramework:AlternateStart.IsSelected("legends.fo3")
            (Game.GetFormFromFile(0x000800, "B21_LegendsOfTheWasteland.esp") as B21_LotW_AlternateStartFNV).StartMainQuest()
            (Game.GetFormFromFile(0x000801, "B21_LegendsOfTheWasteland.esp") as B21_LotW_AlternateStartFO3).StartMainQuest()
        EndIf
    EndIf
    Stop()
EndEvent
