#include "pch.h"
#include "AlternateStart.h"

#include "fusionframework/AlternateStart.h"

namespace b21lotw::alternatestart
{
    void Register()
    {
        fusionframework::alternatestart::Register("legends.fnv", "Legends of the Wasteland: Mojave (New Vegas' opening)");
        fusionframework::alternatestart::Register("legends.fo3", "Legends of the Wasteland: Capital Wasteland (Fallout 3's opening)");
        // VCG00 stage 0 plays FNVIntro.bk2 itself; Fallout 3 played its intro from the engine (BACUP's Video/B21Legacy copy).
        fusionframework::alternatestart::ReplaceIntro("legends.fnv", "");
        fusionframework::alternatestart::ReplaceIntro("legends.fo3", "B21Legacy/Fallout INTRO Vsk.bk2");
    }
}
