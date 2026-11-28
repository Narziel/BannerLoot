// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#pragma once

#include "Config.h"

// Report in BannerLoot.log, after the swap: for each family, its chests, what they can give (pieces of
// the faction, gear of another faction by material, ammo, staves, the rest) and the path that brings
// each foreign piece. With "full", every entry of the family's lists and chests too.
namespace Survey
{
	void Run(const Config& a_config);
}
