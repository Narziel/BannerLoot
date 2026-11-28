// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#pragma once

// Data/SKSE/Plugins/BannerLoot/BannerLoot.json, read at data load and at each game load.
struct Config
{
	struct Replacement
	{
		std::string              to;
		std::vector<std::string> from;
		bool                     victims{ true };  // false: no victims' share for this one (special loot)
	};

	struct Family
	{
		std::vector<std::string> lists;       // faction lists whose generic entries are swapped
		std::vector<std::string> containers;  // chests whose own entries are swapped (a shared list stays intact)
		bool                     autoChests{ true };    // also every chest that holds one of `lists` directly
		bool                     autoSublists{ true };  // also mod sub-lists used only by the family's lists
		std::vector<Replacement> replace;  // generic list -> faction list
		// What belongs to the faction, for the survey and for the faction weapons that mods put in the
		// generic lists (added to a copy of the faction list): material keywords (EditorID), pieces, and
		// plugins whose every weapon and armor belongs to the faction.
		std::vector<std::string> factionKeywords;
		std::vector<std::string> factionItems;
		std::vector<std::string> factionPlugins;
		// Tier (P1-P8) of the faction's pieces that carry no material keyword of the tier table (falmer armor).
		int factionTier{ 0 };
		// Percent of the replaced entries left to the original list: the victims' loot (design sheet § 9.4).
		int victims{ 0 };
		// Unset: the global "apply". Lets a family be applied while the others stay a dry run.
		std::optional<bool> apply;
		// Lists of the game kept as they are inside the family's targets: not copied by the tier gate
		// (jewelry, scrolls… of a commander's chest; Every Loot Counts handles them).
		std::vector<std::string> ungated;
	};

	// A leveled list made at launch, named "@name" in a replacement. A piece whose plugin is missing is
	// skipped; an empty list falls back to `fallback`.
	struct CreatedList
	{
		struct Item
		{
			std::string              form;
			std::uint16_t            level{ 1 };
			std::vector<std::string> onlyIf;  // kept only if one of these plugins is loaded
			std::vector<std::string> unless;  // skipped if one of these plugins is loaded
			std::uint16_t            count{ 1 };
		};
		std::vector<Item> items;
		std::string       fallback;
		std::string       extends;  // name of another created list whose pieces come first
		std::int8_t       chanceNone{ 0 };  // percent; keeps the chance of the list it replaces
		bool              highest{ false };  // one piece among those of the highest level reached, not among all
		// Filtered enchanted list (design sheet § 9.6): the enchanted pieces of `faction` (a family's name)
		// that these lists can give, each at the first level it comes at. Filled once the family is known.
		std::vector<std::string> enchantedFrom;
		std::string              faction;
		std::string              pieces;  // "weapons" (staves left out), "armor", or empty for both
	};

	enum class Survey
	{
		kOff,
		kSummary,  // a few lines per family: what its chests can give, and where gear of another faction comes from
		kFull      // plus every entry of the family's lists and chests
	};
	Survey survey{ Survey::kSummary };
	// false: nothing is changed, the log says what would be (milestone 2, survey in game).
	bool                               apply{ false };
	// Loot overhauls that win over BannerLoot: a list or chest that one of these plugins edits is left
	// as they made it (Open World Loot, MorrowLoot Ultimate).
	std::vector<std::string>           yieldTo;
	// Tier gate shared with Every Loot Counts (design sheet § 9.2): a piece never comes before the level of
	// its tier. Targets are replaced by copies whose entries are raised to that level.
	struct Tiers
	{
		bool                                     gate{ true };
		std::vector<std::uint16_t>               levels{ 1, 2, 12, 19, 27, 32, 46, 46 };  // P1 to P8
		std::vector<std::pair<std::string, int>> ranks;  // material keyword (EditorID) -> tier
	} tiers;
	std::map<std::string, CreatedList> created;
	// Families applied in the file's order: falmer, forsworn, orc, imperial, sons…
	std::vector<std::pair<std::string, Family>> families;

	// Reads the file; on a missing or invalid file, keeps the defaults (nothing replaced) and says so.
	static Config Load();
};
