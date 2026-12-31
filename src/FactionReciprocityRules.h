#pragma once

namespace b21lotw::faction_reciprocity
{
    // Numeric RE::FIGHT_REACTION values.
    inline constexpr int kAlly = 2;
    inline constexpr int kFriend = 3;

    constexpr bool IsFriendly(int reaction) { return reaction == kAlly || reaction == kFriend; }

    // An explicit reverse entry is authored data, hostile ones included, so only a missing one is filled.
    constexpr bool NeedsReciprocal(int reaction, bool samePlugin, bool targetNamesSource)
    {
        return IsFriendly(reaction) && !samePlugin && !targetNamesSource;
    }
}
