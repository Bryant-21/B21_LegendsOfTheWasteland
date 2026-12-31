# Legends of the Wasteland

The companion for [BACUP](https://github.com/Bryant-21/bacup)'s Fallout: New Vegas and Fallout 3 conversions. You need your
own copy of the games: BACUP converts them, and this makes them play by their old rules. Each part switches on only for
content that was converted.

## Requirements

- Fallout 4 Old Gen 1.10.163, Next Gen 1.10.984 or the latest Anniversary Edition (1.11.x).
- F4SE and Address Library, for your version of the game.
- [Fusion Framework](https://github.com/Bryant-21/fusion-framework-fo4) 4.1.0 or later.
- Fusion HUD, which draws the skill menus and the casino tables.
- BACUP's conversion of Fallout: New Vegas, with or without Fallout 3. The installer asks which you converted.

## Settings

In game: pause menu, MOD SETTINGS, BACUP, Legends of the Wasteland. The file is
`Data/F4SE/Plugins/B21_LegendsOfTheWasteland.toml`. Changes apply the next time the game starts. All are under `[Features]`
and on by default.

* Skills (`bSkills`) - Skills, perks, traits, skill books and weapon skill damage, for a character who started in either game.
* Legacy stats (`bLegacyStats`) - The old formulas for actor stats.
* Creature weapons (`bCreatureWeapons`) - Converted creatures attack with their own weapons.
* Legacy weapon ammo (`bLegacyWeaponAmmo`) - Converted weapons use their old ammo.
* Radiation (`bFnvRadiation`) - Radiation as in New Vegas.
* Image spaces (`bFnvImageSpace`) - Converted screen effects.
* Property sequences (`bPropertySequences`) - Converted scripted property changes.
* Recipe menus (`bRecipeMenu`) - Workbench, campfire and reloading bench recipes, ammo breakdown included.
* Casino and Caravan (`bMinigames`) - Caravan, blackjack, roulette and slots.

## For mod authors

`include/B21LegendsSkillsAPI.h` and `include/B21LegendsMinigamesAPI.h` are the interfaces other F4SE plugins can use.

## Building from source

Needs Visual Studio with C++23 and [xmake](https://xmake.io). Clone with submodules, then:

```
xmake f -p windows -a x64 -m releasedbg -y
xmake build B21_LegendsOfTheWasteland
```

The DLL, its config and the translation tables are staged in `F4SE/Plugins`.

How AI tools were used: [AI_CONTRIBUTIONS.md](AI_CONTRIBUTIONS.md).

## License

Copyright (C) 2026 Bryant21

GPL-3.0, see [LICENSE](LICENSE).
