// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#include "Survey.h"

#include "Forms.h"
#include "Swap.h"

namespace Survey
{
	namespace
	{
		constexpr std::uint32_t kMaxDepth = 16;  // safety net against a list that contains itself
		constexpr std::size_t   kPaths = 12;      // foreign paths shown per family in the summary

		enum class Kind
		{
			kFaction,  // weapon or armor of the family's faction
			kForeign,  // weapon or armor of another faction or of no faction
			kForeignLow,  // the same, but only below some level (the original list kept under the faction's first level)
			kAmmo,
			kStaff,
			kOther,  // gold, gems, potions, scrolls, clothes, jewelry…
			kCount
		};
		constexpr const char* kKindNames[] = { "faction", "foreign gear", "foreign gear only at low levels", "ammo", "staves", "other" };
		constexpr std::size_t kKinds = static_cast<std::size_t>(Kind::kCount);

		// What belongs to a family, resolved from the config.
		struct Faction
		{
			std::vector<RE::BGSKeyword*>    keywords;
			std::unordered_set<RE::FormID>  items;
			std::unordered_set<std::string> plugins;
		};

		bool SameText(std::string_view a, std::string_view b)
		{
			return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
				return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
			});
		}

		Faction Resolve(const Config::Family& a_family)
		{
			Faction out;
			auto*   dh = RE::TESDataHandler::GetSingleton();
			for (const auto& edid : a_family.factionKeywords) {
				for (auto* kw : dh->GetFormArray<RE::BGSKeyword>()) {
					const char* name = kw ? kw->GetFormEditorID() : nullptr;
					if (name && edid == name) {
						out.keywords.push_back(kw);
						break;
					}
				}
			}
			for (const auto& ref : a_family.factionItems) {
				if (auto* form = Forms::Resolve(ref)) {
					out.items.insert(form->GetFormID());
				}
			}
			for (const auto& plugin : a_family.factionPlugins) {
				std::string lower(plugin);
				std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				out.plugins.insert(lower);
			}
			return out;
		}

		// The first material keyword of a piece (EditorID containing "Material"), or "no material keyword".
		std::string Material(const RE::TESForm* a_form)
		{
			const auto* kwForm = a_form ? a_form->As<RE::BGSKeywordForm>() : nullptr;
			if (kwForm) {
				for (std::uint32_t i = 0; i < kwForm->numKeywords; ++i) {
					const auto* kw = kwForm->keywords[i];
					const char* edid = kw ? kw->GetFormEditorID() : nullptr;
					if (edid && std::string_view{ edid }.find("Material") != std::string_view::npos) {
						return edid;
					}
				}
			}
			return "no material keyword";
		}

		Kind Classify(RE::TESForm* a_form, const Faction& a_faction)
		{
			if (!a_form) {
				return Kind::kOther;
			}
			const bool listed = a_faction.items.contains(a_form->GetFormID());
			if (const auto* file = a_form->GetFile(0); !listed && file) {
				std::string lower(file->GetFilename());
				std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				if (a_faction.plugins.contains(lower) && (a_form->Is(RE::FormType::Weapon) || a_form->Is(RE::FormType::Armor) || a_form->Is(RE::FormType::Ammo))) {
					return Kind::kFaction;
				}
			}
			if (a_form->Is(RE::FormType::Ammo)) {
				return listed ? Kind::kFaction : Kind::kAmmo;
			}
			const bool weapon = a_form->Is(RE::FormType::Weapon);
			const bool armor = a_form->Is(RE::FormType::Armor);
			if (!weapon && !armor) {
				return Kind::kOther;
			}
			if (weapon) {
				if (auto* weap = a_form->As<RE::TESObjectWEAP>(); weap && weap->IsStaff()) {
					return listed ? Kind::kFaction : Kind::kStaff;
				}
			}
			if (armor) {
				// Jewelry and clothing are not "gear" for this mod.
				auto* arm = a_form->As<RE::TESObjectARMO>();
				if (arm && !arm->IsHeavyArmor() && !arm->IsLightArmor() && !arm->IsShield()) {
					return Kind::kOther;
				}
			}
			if (listed) {
				return Kind::kFaction;
			}
			const auto* kwForm = a_form->As<RE::BGSKeywordForm>();
			if (kwForm && std::ranges::any_of(a_faction.keywords, [&](auto* kw) { return kwForm->HasKeyword(kw); })) {
				return Kind::kFaction;
			}
			return Kind::kForeign;
		}

		bool Enchanted(const RE::TESForm* a_form)
		{
			if (const auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr) {
				return weap->formEnchanting != nullptr;
			}
			const auto* armor = a_form ? a_form->As<RE::TESObjectARMO>() : nullptr;
			return armor && armor->formEnchanting != nullptr;
		}

		// What a family's chests can give, with the path that brings each foreign piece: "chest > its entry
		// > the entry of that list". That path is what a player adds to the config.
		struct Traced
		{
			std::array<std::uint32_t, kKinds>               counts{};
			std::array<std::uint32_t, kKinds>               enchanted{};  // of which enchanted
			std::map<std::string, std::uint32_t>            foreignViaPlain;
			std::unordered_map<RE::FormID, Kind>            seen;
			std::uint16_t                                   lowCap{ 0 };  // highest level foreign gear stops at, when it stops
			std::map<std::string, std::uint32_t>            foreignByMaterial;
			std::map<std::string, std::vector<std::string>> foreignVia;  // path -> a few pieces
			std::map<std::string, std::uint32_t>            foreignViaCount;
		};

		constexpr std::uint16_t kNoCap = 0xFFFF;

		// a_min / a_max: the player levels at which this path can be taken. A list that gives only its
		// highest level reached closes each entry at the level of the next one (the original list kept
		// under the faction's first level stops there).
		void Trace(RE::TESForm* a_form, const Faction& a_faction, Traced& a_out, std::unordered_set<std::uint64_t>& a_visited,
			const std::string& a_via, std::uint32_t a_depth, std::uint16_t a_min = 1, std::uint16_t a_max = kNoCap)
		{
			if (!a_form || a_depth > kMaxDepth) {
				return;
			}
			const bool capped = a_max != kNoCap;
			if (auto* list = a_form->As<RE::TESLevItem>()) {
				if (!a_visited.insert((static_cast<std::uint64_t>(list->GetFormID()) << 1) | (capped ? 1u : 0u)).second) {
					return;
				}
				const bool allLevels = (list->llFlags & RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel) != 0;
				for (const auto& entry : list->entries) {
					const auto lo = (std::max)(a_min, entry.level);
					auto       hi = a_max;
					if (!allLevels) {
						for (const auto& other : list->entries) {
							if (other.level > entry.level && other.level - 1 < hi) {
								hi = static_cast<std::uint16_t>(other.level - 1);
							}
						}
					}
					if (lo > hi) {
						continue;
					}
					// The path keeps the first two levels below the chest.
					const auto via = a_depth < 2 ? std::format("{} > {}", a_via, Forms::Label(entry.form)) : a_via;
					Trace(entry.form, a_faction, a_out, a_visited, via, a_depth + 1, lo, hi);
				}
				return;
			}
			auto kind = Classify(a_form, a_faction);
			if (kind == Kind::kForeign && capped) {
				kind = Kind::kForeignLow;
				a_out.lowCap = (std::max)(a_out.lowCap, a_max);
			}
			const bool ench = Enchanted(a_form);
			if (auto it = a_out.seen.find(a_form->GetFormID()); it != a_out.seen.end()) {
				if (!(it->second == Kind::kForeignLow && kind == Kind::kForeign)) {
					return;
				}
				// Seen first below a level only, reachable at every level after all.
				--a_out.counts[static_cast<std::size_t>(Kind::kForeignLow)];
				if (ench) {
					--a_out.enchanted[static_cast<std::size_t>(Kind::kForeignLow)];
				}
			}
			a_out.seen[a_form->GetFormID()] = kind;
			++a_out.counts[static_cast<std::size_t>(kind)];
			if (ench) {
				++a_out.enchanted[static_cast<std::size_t>(kind)];
			}
			if (kind != Kind::kForeign) {
				return;
			}
			if (!ench) {
				++a_out.foreignByMaterial[Material(a_form)];
				++a_out.foreignViaPlain[a_via];
			}
			++a_out.foreignViaCount[a_via];
			auto& items = a_out.foreignVia[a_via];
			if (items.size() < 3) {
				items.push_back(std::format("{} [{}]", Forms::Named(a_form), a_form->GetFile(0) ? a_form->GetFile(0)->GetFilename() : "-"sv));
			}
		}

		std::string Counts(const std::array<std::uint32_t, kKinds>& a_counts, const std::array<std::uint32_t, kKinds>& a_enchanted)
		{
			std::string out;
			for (std::size_t k = 0; k < kKinds; ++k) {
				if (a_counts[k]) {
					const auto plain = a_counts[k] - a_enchanted[k];
					out += a_enchanted[k] ? std::format("{}{} {} ({} plain, {} enchanted)", out.empty() ? "" : ", ", a_counts[k], kKindNames[k], plain, a_enchanted[k]) :
					                        std::format("{}{} {}", out.empty() ? "" : ", ", a_counts[k], kKindNames[k]);
				}
			}
			return out.empty() ? "nothing"s : out;
		}

		const Config::Family* FamilyOf(const Config& a_config, const std::string& a_name)
		{
			auto it = std::ranges::find(a_config.families, a_name, &std::pair<std::string, Config::Family>::first);
			return it != a_config.families.end() ? &it->second : nullptr;
		}

		void Summary(const Config& a_config)
		{
			for (const auto& report : Swap::Reports()) {
				const auto* family = FamilyOf(a_config, report.family);
				if (!family) {
					continue;
				}
				const auto faction = Resolve(*family);
				Traced     traced;
				std::unordered_set<std::uint64_t> visited;  // shared by the family: each list walked once
				std::string                    chestNames;
				for (auto* chest : report.chests) {
					chestNames += std::format("{}{}", chestNames.empty() ? "" : " ; ", Forms::Named(chest));
					chest->ForEachContainerObject([&](RE::ContainerObject& a_obj) {
						Trace(a_obj.obj, faction, traced, visited, std::format("{} > {}", Forms::Label(chest), Forms::Label(a_obj.obj)), 0);
						return RE::BSContainer::ForEachResult::kContinue;
					});
				}
				logger::info("[Summary] {}: {} lists ({} found by themselves), {} chests ({} found by themselves); {} list entries and {} chest entries {}",
					report.family, report.lists, report.foundLists, report.chests.size(), report.foundChests, report.entries, report.chestEntries,
					family->apply.value_or(a_config.apply) ? "replaced" : "would be replaced");
				logger::info("[Summary] {}: chests {}", report.family, chestNames.empty() ? "none"s : chestNames);
				logger::info("[Summary] {}: its chests can give {}", report.family, Counts(traced.counts, traced.enchanted));
				if (traced.counts[static_cast<std::size_t>(Kind::kForeignLow)]) {
					logger::info("[Summary] {}: foreign gear only at low levels: none after level {}", report.family, traced.lowCap);
				}
				if (!traced.foreignByMaterial.empty()) {
					std::vector<std::pair<std::string, std::uint32_t>> byMat(traced.foreignByMaterial.begin(), traced.foreignByMaterial.end());
					std::ranges::sort(byMat, std::greater{}, &std::pair<std::string, std::uint32_t>::second);
					std::string text;
					for (const auto& [mat, n] : byMat) {
						text += std::format("{}{} {}", text.empty() ? "" : ", ", n, mat);
					}
					logger::info("[Summary] {}: plain foreign gear by material: {}", report.family, text);
				}
				std::vector<std::pair<std::string, std::uint32_t>> paths(traced.foreignViaCount.begin(), traced.foreignViaCount.end());
				// Paths of plain pieces first (the ones a player sees most), then by number of pieces.
				std::ranges::sort(paths, [&](const auto& a, const auto& b) {
					const auto pa = traced.foreignViaPlain.contains(a.first) ? traced.foreignViaPlain.at(a.first) : 0u;
					const auto pb = traced.foreignViaPlain.contains(b.first) ? traced.foreignViaPlain.at(b.first) : 0u;
					return pa != pb ? pa > pb : a.second > b.second;
				});
				for (std::size_t i = 0; i < paths.size() && i < kPaths; ++i) {
					std::string text;
					for (const auto& item : traced.foreignVia[paths[i].first]) {
						text += text.empty() ? item : " ; " + item;
					}
					logger::info("[Summary] {}: {} foreign ({} plain) via {}: {}", report.family, paths[i].second,
						traced.foreignViaPlain.contains(paths[i].first) ? traced.foreignViaPlain.at(paths[i].first) : 0u, paths[i].first, text);
				}
				if (paths.size() > kPaths) {
					logger::info("[Summary] {}: … {} more paths (\"survey\": \"full\" for every list)", report.family, paths.size() - kPaths);
				}
				for (auto* sub : report.sharedSublists) {
					logger::info("[Summary] {}: sub-list {} holds generic lists but is shared with the rest of the world, kept as is", report.family,
						Forms::Label(sub));
				}
			}
		}

		void Full(const Config& a_config)
		{
			for (const auto& report : Swap::Reports()) {
				const auto* family = FamilyOf(a_config, report.family);
				if (!family) {
					continue;
				}
				const auto faction = Resolve(*family);
				for (auto* chest : report.chests) {
					chest->ForEachContainerObject([&](RE::ContainerObject& a_obj) {
						Traced                         t;
						std::unordered_set<std::uint64_t> v;
						Trace(a_obj.obj, faction, t, v, "", 0);
						logger::info("[Full] {} chest {} (winner {}): x{} {}: {}", report.family, Forms::Named(chest), Forms::Winner(chest), a_obj.count,
							Forms::Named(a_obj.obj), Counts(t.counts, t.enchanted));
						return RE::BSContainer::ForEachResult::kContinue;
					});
				}
				for (auto* list : report.familyLists) {
					logger::info("[Full] {} list {} (winner {}, chance none {} %)", report.family, Forms::Named(list), Forms::Winner(list), list->chanceNone);
					for (const auto& entry : list->entries) {
						Traced                         t;
						std::unordered_set<std::uint64_t> v;
						Trace(entry.form, faction, t, v, "", 0);
						logger::info("[Full]     lvl {:>3} x{} {} (winner {}): {}", entry.level, entry.count, Forms::Named(entry.form), Forms::Winner(entry.form),
							Counts(t.counts, t.enchanted));
					}
				}
			}
		}
	}

	void Run(const Config& a_config)
	{
		if (a_config.survey == Config::Survey::kOff) {
			return;
		}
		for (const auto* dll : { L"EveryLootCounts.dll", L"TombLoot.dll", L"DynamicContainerLoot.dll" }) {
			const bool loaded = REX::W32::GetModuleHandleW(dll) != nullptr;
			logger::info("[Survey] {} {}", std::filesystem::path(dll).string(), loaded ? "loaded" : "not loaded");
		}
		Summary(a_config);
		if (a_config.survey == Config::Survey::kFull) {
			Full(a_config);
		}
	}
}
