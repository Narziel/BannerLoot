// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#pragma once

#include "Config.h"

// Engine copied from TombLoot (design sheet § 4, decision 7). In the faction lists and chests of the
// config, generic entries (LItemWeaponSword…) point to the faction's list instead. Only the entry's
// object changes; level, count and chance none stay as the load order set them. The original objects
// are kept and put back before each new application, so a changed config applies cleanly and removing
// the mod gives the old loot back.
//
// Besides the configured lists and chests, each family finds by itself:
// - the chests that hold one of its lists directly (other mods' places reuse the faction chests);
// - the mod sub-lists used only by its lists and chests, that hold generic lists themselves.
//
// With "apply": false (milestone 2), nothing is written: the log says what would be replaced.
namespace Swap
{
	struct Report
	{
		std::string                         family;
		std::uint32_t                       lists{ 0 };
		std::uint32_t                       foundLists{ 0 };
		std::uint32_t                       entries{ 0 };
		std::vector<RE::TESObjectCONT*>     chests;
		std::uint32_t                       foundChests{ 0 };
		std::uint32_t                       factionWeapons{ 0 };  // faction weapons brought back from the generic lists
		std::uint32_t                       chestEntries{ 0 };
		std::unordered_set<RE::TESLevItem*> sharedSublists;  // hold generic lists, shared with the world: kept
		std::vector<RE::TESLevItem*>        familyLists;     // configured and found
		// Sent to Every Loot Counts (applied families only): the faction's keywords and pieces, protected in its chests.
		std::vector<RE::FormID>             keywords;
		std::vector<RE::FormID>             protectedItems;
		bool                                applied{ false };
	};

	void Apply(const Config& a_config);

	// One report per family, from the last application.
	const std::vector<Report>& Reports();

	// Every Loot Counts sends the tier of each piece (Series::kTiers): kept, then everything applied again
	// with them when the data is already loaded.
	void OnLootMessage(SKSE::MessagingInterface::Message* a_msg);
}
