#pragma once

#include <cstdint>

namespace b21lotw::recipe_menu
{
    // FO4's "Exit workbench?" confirm only queues the hide (ExitCallback::OnAccept sets WorkbenchMenuBase::queueHide);
    // ExamineMenu::AdvanceMovie carries it out only while the player sits (sit state 3). On the proxy bench the player
    // stands (state 0), so the menu stayed open and HideMenu ignored every later Tab while the hide was queued.
    inline bool FinishQueuedHide(bool queueHide, bool hiding, std::int32_t sitSleepState)
    {
        return queueHide && !hiding && sitSleepState == 0;
    }
}
