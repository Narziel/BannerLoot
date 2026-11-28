// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#pragma once

// SKSE messages between the mods of the series (the same file is copied in each mod; keep them identical).
// A message's data lives only while it is dispatched: the receiver copies what it keeps.
namespace Series
{
	// Every Loot Counts -> Every Edge Counts: a find was put in a chest, just before the player sees it.
	inline constexpr std::uint32_t kFindPlaced = 'ELCF';

	struct FindPlaced
	{
		std::uint32_t version{ 1 };
		RE::FormID    chest{ 0 };    // the chest reference
		RE::FormID    item{ 0 };     // the base object put in it
		std::int32_t  count{ 1 };
		std::int32_t  danger{ 0 };   // danger of the place, as Every Loot Counts sees it
		bool          rankUp{ false };  // one material rank above the player's: one quality step less
		bool          boss{ false };    // in the boss chest
	};

	// BannerLoot -> Every Loot Counts: the chests of the faction places and the pieces they protect
	// (BannerLoot design sheet § 8). In these chests, a piece carrying one of the keywords or listed in
	// the items is the faction's own: never lowered, never taken away as noise. Sent after each
	// application (data loaded, game loaded, tiers received): kFactionBegin, one kFactionChest per base
	// chest, then kFactionEnd. A new kFactionBegin replaces everything sent before.
	inline constexpr std::uint32_t kFactionBegin = 'BLFB';
	inline constexpr std::uint32_t kFactionChest = 'BLFC';
	inline constexpr std::uint32_t kFactionEnd = 'BLFE';

	struct FactionBegin
	{
		std::uint32_t version{ 1 };
		std::uint32_t chests{ 0 };  // number of kFactionChest messages that follow
	};

	// Followed in the same message by RE::FormID[keywords] (material keywords), then RE::FormID[items]
	// (weapons, armor and ammo: every faction piece the chest can give through BannerLoot's lists).
	struct FactionChest
	{
		std::uint32_t version{ 1 };
		RE::FormID    chest{ 0 };       // base container (TESObjectCONT)
		char          family[16]{};     // "falmer", "orc"…, for the log
		std::uint32_t keywords{ 0 };
		std::uint32_t items{ 0 };
	};
	static_assert(sizeof(FactionChest) == 32);

	struct FactionEnd
	{
		std::uint32_t version{ 1 };
		std::uint32_t chests{ 0 };
	};

	// Every Loot Counts -> BannerLoot: the tier (P1..P8) of each piece as Every Loot Counts classifies it
	// (material keywords, then rarity for pieces without one), and the level of each tier
	// ("vanilla_levels"). Sent once its pools are built; BannerLoot then applies again with them.
	inline constexpr std::uint32_t kTiers = 'ELCT';

	// Followed in the same message by TierEntry[count].
	struct Tiers
	{
		std::uint32_t version{ 1 };
		std::uint16_t levels[8]{};  // level of P1..P8
		std::uint32_t count{ 0 };
	};
	static_assert(sizeof(Tiers) == 24);

	struct TierEntry
	{
		RE::FormID    form{ 0 };  // weapon, armor or ammo
		std::uint32_t tier{ 0 };  // 1..8
	};
	static_assert(sizeof(TierEntry) == 8);
}
