# BannerLoot

SKSE plugin for Skyrim Anniversary Edition: the chests of the living factions hold the factions' own gear. Falmer hives give Falmer weapons and armor, Forsworn camps give Forsworn gear, orc strongholds give orcish steel, Legion and Stormcloak forts give their armories' weapons and uniforms, necromancers and hagravens keep staves and robes instead of a warrior's gear. No ESP, no Papyrus script; the lists are fixed in memory at launch, after every other plugin and loot patch.

Copyright (C) 2026 narziel.

## How it works

At data load (and again at each game load), for each family (`falmer`, `forsworn`, `orc`, `imperial`, `sons`, `warlock`, `hagraven`, and the optional `vampire`):

1. **By lists** (Falmers, Forsworn, whose wrapper lists serve only their chests): the generic entries of the family's lists (`LItemWeaponSword`, `LItemArmorCuirassAny`, `LItemEnchWeaponAny`…) point to the faction's list instead. Only the entry's object changes: level, count and chance none stay as the load order set them.
2. **By chests** (orcs, the two civil war camps, warlocks, hagravens, vampires, whose wrappers are shared with bandits, the Emperor's chest, the Soul Cairn or every other chest): the entries are replaced in the family's chests only, by lists made at launch with the same chance of nothing. Warlocks (necromancers, conjurers, mages) get a staff, an enchanted robe, a spell tome or enchanted jewelry instead of a generic special item, and robes instead of the chief's iron and steel; hagravens, who rule the Forsworn camps, get half Forsworn gear, half staves and enchanted robes.
3. **Victims' loot**: in Falmer and Forsworn chests, one replaced entry in three keeps the original list. They raid travellers; some of what they hoard is not theirs.
4. **Tier gate**, shared with Every Loot Counts: a material never comes before the player level of its tier (P1 iron 1, P2 steel and imperial 2, P3 Falmer, Dwarven, Elven 12, P4 orcish 19…). The faction lists are replaced by copies raised to those levels; Bethesda's lists, carried by NPCs, are never changed. Below the faction's first level, the chest gives its original loot. At home, a plain faction piece comes at its tier's level (orcish armor at 19, not 25), and what would only stand in its way is dropped from the copy.
5. **Special loot** of the boss chests (`LItemSpecialLoot10` / `100`, shared with every other boss chest) becomes the faction's special loot, in the family's chests only.
6. **Filtered enchanted lists**: the faction's enchanted pieces are collected at launch from the game's enchanted lists, or from every leveled list of the load order (Madmen and Forsworn Fashion put theirs in their own lists), each at the first level it comes at. A faction with no enchanted piece keeps the game's lists.
7. The original entries are kept and put back before each new application: a changed config applies cleanly, and removing the mod gives the old loot back.

**Loot overhauls that choose for themselves**: when Open World Loot or Morrowloot Ultimate is loaded (`"yield_to"` in the config), the lists and chests they edit are left to them; BannerLoot changes only what they leave untouched. The log names each one it leaves (`left to Open World Loot.esp`).

**Every Loot Counts**: when a version of it that speaks to BannerLoot is loaded, the two exchange SKSE messages. Every Loot Counts sends the tier of every piece it classifies, and BannerLoot applies again with them, so both mods always agree; BannerLoot sends the faction chests and the pieces they protect, which Every Loot Counts then never lowers nor removes there. Without it, BannerLoot uses its own tier table (same values).

A short report in `Documents/My Games/Skyrim Special Edition/SKSE/BannerLoot.log` tells what each family's chests can give, and the path of any gear of another faction.

## Config

`Data/SKSE/Plugins/BannerLoot/BannerLoot.json`, commented. Forms are written `"Plugin.esp|0xLOCALID"`; a form whose plugin is not loaded is skipped. Each family can be turned off (`"enabled": false`) or run dry (`"apply": false`: the log says what would be replaced). It is read again at each game load.

## License

BannerLoot is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. See `COPYING`.

It statically links CommonLibSSE-NG (GPL-3.0-or-later with a Modding Exception), which requires this license, and several MIT/BSD libraries. Their notices are in `THIRD_PARTY_LICENSES.txt`.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

## Building

Requirements: Windows, Visual Studio 2022 (C++ workload), CMake 3.25 or later, and vcpkg with the `VCPKG_ROOT` environment variable set.

1. In `CMakePresets.json`, set `binaryDir` and `FETCHCONTENT_BASE_DIR` to folders on your machine (they point to the author's `G:/Skyrim/_build` folder).
2. Configure and build:
   ```
   cmake --preset vs2022
   cmake --build --preset release
   ```
   CommonLibSSE-NG is downloaded at configure time, pinned to v13.0.0. vcpkg installs the other libraries listed in `vcpkg.json`, pinned by its `builtin-baseline`.
3. Optional:
   - `cmake --build --preset release --target package_mod` builds the release archive.
   - `cmake --build --preset release --target package_source` builds the source archive from the last commit.
   - `-DBANNERLOOT_DEPLOY=ON -DBANNERLOOT_DEPLOY_DIR=<your MO2 mod folder>` copies the DLL and the config to a Mod Organizer 2 mod after each build.

## Layout

```
src/
  main.cpp            SKSE loading, logs, steps at data load and game load
  Config.*            JSON reading
  Forms.*             "Plugin|0xID" references, labels for the log
  Swap.*              lists made at launch, tier gate, filtered enchanted lists, swap of lists and chests, restore
  Survey.*            report in the log (summary or full survey)
  Series/Messages.h   SKSE messages shared with Every Loot Counts (the same file in each mod of the series)
config/
  BannerLoot.json     default config, installed to Data/SKSE/Plugins/BannerLoot/
docs/
  CONCEPTION.md       design sheet (French): survey of the factions' lists and chests, decisions, milestones
  releve/             Perl scripts of the offline survey of the load order
```
