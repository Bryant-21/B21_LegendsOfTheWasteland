#pragma once

namespace b21lotw::perk_features
{
    // The converted FNV perks FO4 has no perk entry for: Quick Draw, Meltdown, Boone's Spotter, Rex's Search and Mark
    // and ED-E's Enhanced Sensors. BACUP keeps each perk without its entry; owning it is what turns the effect on.
    // Call at kGameDataReady, after skills::Install (Meltdown asks it for a weapon's skill).
    bool Install();
}
