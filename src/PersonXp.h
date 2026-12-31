#pragma once

namespace b21lotw::person_xp
{
    // Call at kGameDataReady, and again after a load: a save restores the base data of people whose base a script changed.
    void Apply();
}
