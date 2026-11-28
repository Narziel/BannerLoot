// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#include "Swap.h"

#include "Forms.h"
#include "Series/Messages.h"

namespace Swap
{
	namespace
	{
		struct Saved
		{
			RE::TESLevItem* list;
			std::uint32_t   index;
			RE::TESForm*    original;
		};
		std::vector<Saved> saved;  // entries changed by the last application

		struct SavedChest
		{
			RE::TESObjectCONT*    chest;
			std::uint32_t         index;
			RE::TESBoundObject*   original;
		};
		std::vector<SavedChest> savedChests;

		void Restore()
		{
			for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
				if (it->index < it->list->entries.size()) {
					it->list->entries[it->index].form = it->original;
				}
			}
			for (auto it = savedChests.rbegin(); it != savedChests.rend(); ++it) {
				if (it->index < it->chest->numContainerObjects && it->chest->containerObjects[it->index]) {
					it->chest->containerObjects[it->index]->obj = it->original;
				}
			}
			if (!saved.empty() || !savedChests.empty()) {
				logger::info("[Swap] {} list entries and {} chest entries restored before applying again", saved.size(), savedChests.size());
			}
			saved.clear();
			savedChests.clear();
		}

		// Lists made at launch, by name. Made once per session; refilled at each application.
		std::map<std::string, RE::TESLevItem*> made;
		// What "@name" points to for this application: the made list, or its fallback when empty.
		std::map<std::string, RE::TESLevItem*> targets;

		bool Loaded(const std::string& a_plugin)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			return dh && (dh->LookupLoadedModByName(a_plugin) || dh->LookupLoadedLightModByName(a_plugin));
		}

		// "Plugin|0xID" or "@name" (a list made in the first pass).
		RE::TESLevItem* ResolveList(const std::string& a_ref)
		{
			if (a_ref.empty()) {
				return nullptr;
			}
			if (a_ref.starts_with('@')) {
				auto it = targets.find(a_ref.substr(1));
				return it != targets.end() ? it->second : nullptr;
			}
			auto* form = Forms::Resolve(a_ref);
			return form ? form->As<RE::TESLevItem>() : nullptr;
		}

		void Fill(const std::string& a_name, RE::TESLevItem* a_list, std::vector<RE::LEVELED_OBJECT>& a_entries, std::int8_t a_chanceNone,
			bool a_highest, std::uint32_t a_missing)
		{
			std::ranges::stable_sort(a_entries, {}, &RE::LEVELED_OBJECT::level);  // the engine reads entries by rising level
			if (a_entries.size() > 255) {
				a_entries.resize(255);
			}
			a_list->entries.resize(static_cast<std::uint32_t>(a_entries.size()));
			for (std::uint32_t i = 0; i < a_entries.size(); ++i) {
				a_list->entries[i] = a_entries[i];
			}
			a_list->numEntries = static_cast<std::uint8_t>(a_entries.size());
			a_list->chanceNone = a_chanceNone;
			// "Highest": one piece among those of the highest level reached, as Bethesda's boss gold.
			a_list->llFlags = a_highest ? RE::TESLeveledList::kCalculateForEachItemInCount : RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel;
			a_list->chanceGlobal = nullptr;

			std::string text;
			for (const auto& e : a_entries) {
				text += std::format("{}{}{} (lvl {})", text.empty() ? "" : " ; ", Forms::Named(e.form), e.count > 1 ? std::format(" x{}", e.count) : ""s, e.level);
			}
			logger::info("[Created] @{} 0x{:08X}: {} pieces, {} skipped: {}", a_name, a_list->GetFormID(), a_entries.size(), a_missing, text);
		}

		void BuildCreated(const Config& a_config)
		{
			targets.clear();
			auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::TESLevItem>();

			// 1. The pieces of each list: missing plugin, or condition on the load order not met -> skipped.
			struct Pending
			{
				std::vector<RE::LEVELED_OBJECT>   entries;
				std::vector<const Config::CreatedList::Item*> lists;  // "@name" pieces, resolved once every list exists
				std::uint32_t                     missing{ 0 };
			};
			std::map<std::string, Pending> pending;
			for (const auto& [name, spec] : a_config.created) {
				auto& p = pending[name];
				for (const auto& item : spec.items) {
					const bool wanted = (item.onlyIf.empty() || std::ranges::any_of(item.onlyIf, Loaded)) &&
					                    std::ranges::none_of(item.unless, Loaded);
					if (wanted && item.form.starts_with('@')) {
						p.lists.push_back(&item);
						continue;
					}
					auto* form = wanted ? Forms::Resolve(item.form) : nullptr;
					// Gear, leveled lists, and treasure (ingots, ore, gems are misc items).
					if (!form || !(form->Is(RE::FormType::Armor) || form->Is(RE::FormType::Weapon) || form->Is(RE::FormType::LeveledItem) ||
									  form->Is(RE::FormType::Misc))) {
						++p.missing;
						continue;
					}
					p.entries.push_back({ form, item.count, item.level, 0, nullptr });
				}
				if (p.entries.empty() && p.lists.empty() && spec.enchantedFrom.empty()) {
					continue;
				}
				auto*& list = made[name];
				if (!list) {
					list = factory ? factory->Create() : nullptr;
				}
				if (!list) {
					logger::error("[Created] @{}: leveled list factory failed, its replacements are skipped", name);
					continue;
				}
				targets[name] = list;
			}

			// 2. Fallbacks, once every list exists ("@name" allowed): an empty list is replaced by its
			// fallback; a list with nothing at level 1 gets its fallback at level 1, otherwise it would
			// give nothing to a low-level player.
			for (const auto& [name, spec] : a_config.created) {
				if (!targets.contains(name)) {
					auto* fallback = ResolveList(spec.fallback);
					targets[name] = fallback;
					logger::info("[Created] @{}: no piece ({} skipped), fallback {}", name, pending[name].missing,
						fallback ? Forms::Label(fallback) : "none (its replacements are skipped)"s);
				}
			}
			// 3. "@name" pieces, then fill.
			for (const auto& [name, spec] : a_config.created) {
				auto& p = pending[name];
				auto  it = targets.find(name);
				if (it == targets.end() || !made.contains(name) || it->second != made[name]) {
					continue;  // no list of its own: its fallback stands in
				}
				if (!spec.enchantedFrom.empty()) {
					continue;  // filled by FillEnchanted, once the families are known
				}
				for (const auto* item : p.lists) {
					auto* sub = ResolveList(item->form);
					if (!sub || sub == it->second) {
						++p.missing;
						logger::warn("[Created] @{}: {} unknown, empty or itself, skipped", name, item->form);
						continue;
					}
					p.entries.push_back({ sub, item->count, item->level, 0, nullptr });
				}
				if (p.entries.empty()) {
					logger::warn("[Created] @{}: none of its lists exists, it gives nothing", name);
				}
				auto* fallback = ResolveList(spec.fallback);
				if (fallback && fallback != it->second && std::ranges::none_of(p.entries, [](const auto& e) { return e.level <= 1; })) {
					p.entries.push_back({ fallback, 1, 1, 0, nullptr });
				}
				Fill(name, it->second, p.entries, spec.chanceNone, spec.highest, p.missing);
			}
		}

		RE::TESLevItem* Target(const std::string& a_ref)
		{
			return ResolveList(a_ref);
		}

		// Who references each leveled list: other lists, chests, and the rest of the world (NPC
		// inventories, death items, outfits). Built after Restore, so from the original entries.
		struct Users
		{
			std::vector<RE::TESLevItem*>    lists;
			std::vector<RE::TESObjectCONT*> chests;
			bool                            world{ false };
		};
		std::unordered_map<RE::TESLevItem*, Users> users;

		void BuildUsers()
		{
			users.clear();
			auto* dh = RE::TESDataHandler::GetSingleton();
			for (auto* lvli : dh->GetFormArray<RE::TESLevItem>()) {
				if (!lvli) {
					continue;
				}
				for (const auto& entry : lvli->entries) {
					if (auto* child = entry.form ? entry.form->As<RE::TESLevItem>() : nullptr) {
						users[child].lists.push_back(lvli);
					}
				}
			}
			for (auto* cont : dh->GetFormArray<RE::TESObjectCONT>()) {
				if (!cont) {
					continue;
				}
				cont->ForEachContainerObject([&](RE::ContainerObject& a_obj) {
					if (auto* child = a_obj.obj ? a_obj.obj->As<RE::TESLevItem>() : nullptr) {
						users[child].chests.push_back(cont);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			for (auto* npc : dh->GetFormArray<RE::TESNPC>()) {
				if (!npc) {
					continue;
				}
				if (npc->deathItem) {
					users[npc->deathItem].world = true;
				}
				npc->ForEachContainerObject([&](RE::ContainerObject& a_obj) {
					if (auto* child = a_obj.obj ? a_obj.obj->As<RE::TESLevItem>() : nullptr) {
						users[child].world = true;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			for (auto* outfit : dh->GetFormArray<RE::BGSOutfit>()) {
				if (!outfit) {
					continue;
				}
				for (auto* item : outfit->outfitItems) {
					if (auto* child = item ? item->As<RE::TESLevItem>() : nullptr) {
						users[child].world = true;
					}
				}
			}
		}

		std::vector<Report>                 reports;
		std::unordered_set<RE::TESLevItem*> allFamilyLists;  // every family's lists, configured and found
		bool                                dryRun{ true };  // "apply": false: nothing is written, the log says what would be
		std::vector<std::string>            yieldTo;         // "yield_to": loot overhauls that win over BannerLoot

		std::uint32_t SwapList(const char* a_name, RE::TESLevItem* a_list, const std::unordered_map<RE::TESForm*, RE::TESLevItem*>& a_table,
			const char* a_how)
		{
			std::uint32_t changed = 0;
			for (std::uint32_t i = 0; i < a_list->entries.size(); ++i) {
				auto& entry = a_list->entries[i];
				auto  it = entry.form ? a_table.find(entry.form) : a_table.end();
				if (it == a_table.end()) {
					continue;
				}
				if (dryRun) {
					logger::info("[Swap] WOULD {} {} #{} lvl {} x{}: {} -> {}", a_name, Forms::Label(a_list), i, entry.level, entry.count,
						Forms::Named(entry.form), Forms::Named(it->second));
				} else {
					logger::debug("[Swap] {} {} #{} lvl {} x{}: {} -> {}", a_name, Forms::Label(a_list), i, entry.level, entry.count,
						Forms::Label(entry.form), Forms::Label(it->second));
					saved.push_back({ a_list, i, entry.form });
					entry.form = it->second;
				}
				++changed;
			}
			logger::info("[Swap] {} {}list {} (winner {}): {} of {} entries {}", a_name, a_how, Forms::Label(a_list), Forms::Winner(a_list),
				changed, a_list->entries.size(), dryRun ? "would be replaced" : "replaced");
			return changed;
		}

		std::uint32_t SwapChest(const char* a_name, RE::TESObjectCONT* a_chest, const std::unordered_map<RE::TESForm*, RE::TESLevItem*>& a_table)
		{
			std::uint32_t changed = 0;
			for (std::uint32_t i = 0; i < a_chest->numContainerObjects; ++i) {
				auto* obj = a_chest->containerObjects[i];
				auto  it = obj && obj->obj ? a_table.find(obj->obj) : a_table.end();
				if (it == a_table.end()) {
					continue;
				}
				logger::info("[Swap] {}{} chest {} #{} x{}: {} -> {}", dryRun ? "WOULD " : "", a_name, Forms::Named(a_chest), i, obj->count, Forms::Label(obj->obj),
					Forms::Named(it->second));
				if (!dryRun) {
					savedChests.push_back({ a_chest, i, obj->obj });
					obj->obj = it->second;
				}
				++changed;
			}
			return changed;
		}

		// The keywords of "faction_keywords", by EditorID. An unknown one is noted and skipped.
		std::vector<RE::BGSKeyword*> FactionKeywords(const std::vector<std::string>& a_edids)
		{
			std::vector<RE::BGSKeyword*> out;
			if (a_edids.empty()) {
				return out;
			}
			auto* dh = RE::TESDataHandler::GetSingleton();
			for (const auto& edid : a_edids) {
				RE::BGSKeyword* found = nullptr;
				for (auto* kw : dh->GetFormArray<RE::BGSKeyword>()) {
					const char* name = kw ? kw->GetFormEditorID() : nullptr;
					if (name && edid == name) {
						found = kw;
						break;
					}
				}
				if (found) {
					out.push_back(found);
				} else {
					logger::warn("[Faction] keyword {} not found, skipped", edid);
				}
			}
			return out;
		}

		bool IsFactionWeapon(RE::TESForm* a_form, const std::vector<RE::BGSKeyword*>& a_keywords)
		{
			// Plain weapons only: enchanted lists keep their own pieces and odds.
			auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
			return weap && !weap->formEnchanting && weap->GetPlayable() && std::ranges::any_of(a_keywords, [&](auto* kw) { return weap->HasKeyword(kw); });
		}

		// Every faction weapons a list can give, with the lowest level it can come at.
		void CollectFactionWeapons(RE::TESForm* a_form, std::uint16_t a_level, const std::vector<RE::BGSKeyword*>& a_keywords,
			std::unordered_set<RE::TESLevItem*>& a_visited, std::map<RE::TESForm*, std::uint16_t>& a_found)
		{
			if (IsFactionWeapon(a_form, a_keywords)) {
				auto [it, added] = a_found.try_emplace(a_form, a_level);
				if (!added) {
					it->second = (std::min)(it->second, a_level);
				}
				return;
			}
			auto* list = a_form ? a_form->As<RE::TESLevItem>() : nullptr;
			if (!list || !a_visited.insert(list).second) {
				return;
			}
			for (const auto& entry : list->entries) {
				CollectFactionWeapons(entry.form, (std::max)(a_level, entry.level), a_keywords, a_visited, a_found);
			}
		}

		// Everything a list can give, sub-lists included.
		void CollectAll(RE::TESForm* a_form, std::unordered_set<RE::TESForm*>& a_out)
		{
			if (!a_form || !a_out.insert(a_form).second) {
				return;
			}
			if (auto* list = a_form->As<RE::TESLevItem>()) {
				for (const auto& entry : list->entries) {
					CollectAll(entry.form, a_out);
				}
			}
		}

		// Copies of faction lists with the faction weapons of their sources, by "family|list". Made once per
		// session, refilled at each application.
		std::map<std::string, RE::TESLevItem*> factionCopies;

		// The faction list, or a copy of it that also holds the faction weapons found in its generic sources
		// and not already in it. The faction list itself is never changed: NPCs carry it too.
		RE::TESLevItem* WithFactionWeapons(const std::string& a_family, RE::TESLevItem* a_target, const std::vector<RE::TESForm*>& a_sources,
			const std::vector<RE::BGSKeyword*>& a_keywords, std::uint32_t& a_count)
		{
			std::map<RE::TESForm*, std::uint16_t> found;
			std::unordered_set<RE::TESLevItem*>   visited;
			for (auto* source : a_sources) {
				CollectFactionWeapons(source, 1, a_keywords, visited, found);
			}
			std::unordered_set<RE::TESForm*> already;
			CollectAll(a_target, already);
			// Only an faction list of plain weapons takes them (not the enchanted or special loot lists).
			const bool plain = std::ranges::any_of(already, [](RE::TESForm* a_form) {
				auto* weap = a_form->As<RE::TESObjectWEAP>();
				return weap && !weap->formEnchanting;
			});
			if (!plain) {
				return a_target;
			}
			std::erase_if(found, [&](const auto& a_pair) { return already.contains(a_pair.first); });
			if (found.empty()) {
				return a_target;
			}

			auto*& copy = factionCopies[std::format("{}|{}", a_family, Forms::Label(a_target))];
			if (!copy) {
				auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::TESLevItem>();
				copy = factory ? factory->Create() : nullptr;
			}
			if (!copy) {
				logger::error("[Faction] {}: leveled list factory failed, {} keeps its pieces only", a_family, Forms::Label(a_target));
				return a_target;
			}

			std::vector<RE::LEVELED_OBJECT> entries(a_target->entries.begin(), a_target->entries.end());
			std::string                     text;
			for (const auto& [form, level] : found) {
				if (entries.size() >= 255) {
					logger::warn("[Faction] {}: {} is full (255 entries), some faction weapons are left out", a_family, Forms::Label(a_target));
					break;
				}
				entries.push_back({ form, 1, level, 0, nullptr });
				text += std::format("{}{} (lvl {})", text.empty() ? "" : " ; ", Forms::Named(form), level);
				++a_count;
			}
			std::ranges::stable_sort(entries, {}, &RE::LEVELED_OBJECT::level);  // the engine reads entries by rising level
			copy->entries.resize(static_cast<std::uint32_t>(entries.size()));
			for (std::uint32_t i = 0; i < entries.size(); ++i) {
				copy->entries[i] = entries[i];
			}
			copy->numEntries = static_cast<std::uint8_t>(entries.size());
			copy->chanceNone = a_target->chanceNone;
			copy->llFlags = a_target->llFlags;
			copy->chanceGlobal = a_target->chanceGlobal;
			logger::info("[Faction] {}: {} + {} faction weapons from its generic sources, as 0x{:08X}: {}", a_family, Forms::Label(a_target),
				entries.size() - a_target->entries.size(), copy->GetFormID(), text);
			return copy;
		}

		// --- Tier gate shared with Every Loot Counts (design sheet § 9.2) ---

		std::vector<std::uint16_t>                     gateLevels;  // P1 to P8
		std::vector<std::pair<RE::BGSKeyword*, int>>   gateRanks;   // material keyword -> tier
		bool                                           gateOn{ true };
		// Sent by Every Loot Counts (Series::kTiers); used instead of "tiers" when received.
		std::unordered_map<RE::FormID, int>            elcTiers;
		std::vector<std::uint16_t>                     elcLevels;
		bool                                           elcReceived{ false };
		bool                                           appliedOnce{ false };

		// What the family calls its own, for the pieces without a material keyword of the table.
		struct GateCtx
		{
			std::string                     family;
			std::unordered_set<RE::FormID>  items;
			std::unordered_set<std::string> plugins;  // lower case
			int                             factionTier{ 0 };
			std::vector<RE::BGSKeyword*>    keywords;  // "faction_keywords"
			std::unordered_set<RE::TESLevItem*> ungated;  // "ungated": kept as they are
		};

		bool IsEnchanted(RE::TESForm* a_form)
		{
			if (auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr) {
				return weap->formEnchanting != nullptr;
			}
			if (auto* armo = a_form ? a_form->As<RE::TESObjectARMO>() : nullptr) {
				return armo->formEnchanting != nullptr;
			}
			return false;
		}

		std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return out;
		}

		// Tier of a piece: the highest tier of its material keywords; a faction piece without one takes the
		// family's tier; anything else (staves, clothes, potions…) has none and is never raised.
		int TierOf(RE::TESForm* a_form, const GateCtx& a_ctx)
		{
			if (!a_form || !(a_form->Is(RE::FormType::Weapon) || a_form->Is(RE::FormType::Armor) || a_form->Is(RE::FormType::Ammo))) {
				return 0;
			}
			int tier = 0;
			if (elcReceived) {
				// Every Loot Counts' own classification (keywords, then rarity): the two mods never diverge.
				if (auto it = elcTiers.find(a_form->GetFormID()); it != elcTiers.end()) {
					tier = it->second;
				}
			} else if (const auto* kwForm = a_form->As<RE::BGSKeywordForm>()) {
				for (const auto& [kw, t] : gateRanks) {
					if (t > tier && kwForm->HasKeyword(kw)) {
						tier = t;
					}
				}
			}
			if (tier == 0 && a_ctx.factionTier > 0) {
				const auto* file = a_form->GetFile(0);
				if (a_ctx.items.contains(a_form->GetFormID()) || (file && a_ctx.plugins.contains(Lower(file->GetFilename())))) {
					tier = a_ctx.factionTier;
				}
			}
			return tier;
		}

		// A piece the family calls its own: one of its keywords, items or plugins.
		bool IsFactionPiece(RE::TESForm* a_form, const GateCtx& a_ctx)
		{
			if (!a_form || !(a_form->Is(RE::FormType::Weapon) || a_form->Is(RE::FormType::Armor) || a_form->Is(RE::FormType::Ammo))) {
				return false;
			}
			if (const auto* kwForm = a_form->As<RE::BGSKeywordForm>()) {
				if (std::ranges::any_of(a_ctx.keywords, [&](auto* kw) { return kwForm->HasKeyword(kw); })) {
					return true;
				}
			}
			const auto* file = a_form->GetFile(0);
			return a_ctx.items.contains(a_form->GetFormID()) || (file && a_ctx.plugins.contains(Lower(file->GetFilename())));
		}

		std::uint16_t GateLevel(int a_tier)
		{
			return a_tier > 0 && a_tier <= static_cast<int>(gateLevels.size()) ? gateLevels[a_tier - 1] : 1;
		}

		struct Gated
		{
			RE::TESLevItem* list{ nullptr };  // nullptr: nothing left
			std::uint16_t   minLevel{ 1 };
		};
		std::map<std::string, RE::TESLevItem*> gatedCopies;  // made once per session, refilled at each application
		std::map<std::string, RE::TESLevItem*> mixes;        // idem
		std::map<std::string, RE::TESLevItem*> enchantedChunks;  // parts of a filtered enchanted list over 255 pieces

		RE::TESLevItem* Made(std::map<std::string, RE::TESLevItem*>& a_store, const std::string& a_key)
		{
			auto*& list = a_store[a_key];
			if (!list) {
				auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::TESLevItem>();
				list = factory ? factory->Create() : nullptr;
			}
			return list;
		}

		void Store(RE::TESLevItem* a_list, std::vector<RE::LEVELED_OBJECT>& a_entries, std::int8_t a_chanceNone, std::uint8_t a_flags,
			RE::TESGlobal* a_global)
		{
			std::ranges::stable_sort(a_entries, {}, &RE::LEVELED_OBJECT::level);  // the engine reads entries by rising level
			if (a_entries.size() > 255) {
				a_entries.resize(255);
			}
			a_list->entries.resize(static_cast<std::uint32_t>(a_entries.size()));
			for (std::uint32_t i = 0; i < a_entries.size(); ++i) {
				a_list->entries[i] = a_entries[i];
			}
			a_list->numEntries = static_cast<std::uint8_t>(a_entries.size());
			a_list->chanceNone = a_chanceNone;
			a_list->llFlags = static_cast<RE::TESLeveledList::Flag>(a_flags);
			a_list->chanceGlobal = a_global;
		}

		// The list, or a copy whose entries are raised to the level of their tier (sub-lists copied the same
		// way). The list itself is never changed: NPCs carry it too.
		Gated GatedCopy(RE::TESLevItem* a_list, const GateCtx& a_ctx, std::unordered_map<RE::TESLevItem*, Gated>& a_cache, std::uint32_t a_depth = 0)
		{
			if (!gateOn || !a_list) {
				return { a_list, 1 };
			}
			if (auto it = a_cache.find(a_list); it != a_cache.end()) {
				return it->second;
			}
			if (a_ctx.ungated.contains(a_list)) {
				std::uint16_t first = 1;
				if (!a_list->entries.empty()) {
					first = 0xFFFF;
					for (const auto& e : a_list->entries) {
						first = (std::min)(first, e.level);
					}
				}
				return a_cache[a_list] = { a_list, first };
			}
			a_cache[a_list] = { a_list, 1 };  // a list that contains itself stays as it is
			std::vector<RE::LEVELED_OBJECT> entries;
			bool                            changed = false;
			std::uint32_t                   raised = 0;
			std::unordered_set<std::size_t> faction;  // indexes in `entries` of the faction's own pieces
			for (const auto& e : a_list->entries) {
				if (!e.form) {
					continue;
				}
				auto ne = e;
				if (auto* sub = e.form->As<RE::TESLevItem>(); sub && a_depth < 16) {
					const auto g = GatedCopy(sub, a_ctx, a_cache, a_depth + 1);
					if (!g.list) {
						changed = true;
						continue;
					}
					changed = changed || g.list != sub;
					ne.form = g.list;
					ne.level = (std::max)(e.level, g.minLevel);
				} else if (const int tier = TierOf(e.form, a_ctx); tier > 0 && IsFactionPiece(e.form, a_ctx) && !IsEnchanted(e.form)) {
					// At home, a faction piece comes at the level of its tier, no later (orcish at 19, not 25).
					// Enchanted ones keep the level of their enchantment's strength when it is higher.
					ne.level = GateLevel(tier);
					faction.insert(entries.size());
				} else {
					ne.level = (std::max)(e.level, GateLevel(tier));
				}
				if (ne.level != e.level) {
					changed = true;
					++raised;
				}
				entries.push_back(ne);
			}
			// A list that gives only its highest level reached: what is not the faction's and comes with or
			// after its first faction piece would only stand in its way (steel plate gone when orcish arrives).
			std::uint32_t dropped = 0;
			if (!faction.empty() && !(a_list->llFlags & RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel)) {
				std::uint16_t first = 0xFFFF;
				for (const auto i : faction) {
					first = (std::min)(first, entries[i].level);
				}
				std::vector<RE::LEVELED_OBJECT> kept;
				for (std::size_t i = 0; i < entries.size(); ++i) {
					if (faction.contains(i) || entries[i].level < first) {
						kept.push_back(entries[i]);
					} else {
						++dropped;
					}
				}
				if (dropped) {
					entries = std::move(kept);
					changed = true;
				}
			}
			if (a_list->entries.empty()) {
				return a_cache[a_list] = { a_list, 1 };
			}
			if (entries.empty()) {
				return a_cache[a_list] = { nullptr, 1 };
			}
			const auto minLevel = (std::ranges::min)(entries, {}, &RE::LEVELED_OBJECT::level).level;
			if (!changed) {
				return a_cache[a_list] = { a_list, minLevel };
			}
			auto* copy = Made(gatedCopies, std::format("{}|{:08X}", a_ctx.family, a_list->GetFormID()));
			if (!copy) {
				logger::error("[Gate] {}: leveled list factory failed, {} keeps its levels", a_ctx.family, Forms::Label(a_list));
				return a_cache[a_list] = { a_list, 1 };
			}
			Store(copy, entries, a_list->chanceNone, static_cast<std::uint8_t>(a_list->llFlags), a_list->chanceGlobal);
			logger::info("[Gate] {}: {} -> copy 0x{:08X}, {} entries moved to their tier, {} dropped behind the faction's, first level {}", a_ctx.family,
				Forms::Named(a_list), copy->GetFormID(), raised, dropped, minLevel);
			return a_cache[a_list] = { copy, minLevel };
		}

		// Victims' share as small whole numbers: b entries of the original for a entries of the faction, a + b <= 10.
		std::pair<int, int> Ratio(int a_victims)
		{
			std::pair<int, int> best{ 1, 0 };
			double              err = 2.0;
			for (int total = 2; total <= 10; ++total) {
				for (int b = 1; b < total; ++b) {
					const double e = std::abs(static_cast<double>(b) / total - a_victims / 100.0);
					if (e < err - 1e-9) {
						err = e;
						best = { total - b, b };
					}
				}
			}
			return best;
		}

		// What an entry that pointed to `a_from` now points to:
		// - with a victims' share: a list giving the faction's (gated) list a times and the original b times,
		//   the original alone below the faction's first level;
		// - without, when the faction's list starts above level 1: the original below, the faction's from there;
		// - otherwise the faction's list itself.
		RE::TESLevItem* Mix(const std::string& a_family, RE::TESForm* a_from, const Gated& a_target, int a_victims)
		{
			if (!a_target.list) {
				return nullptr;
			}
			if (a_victims <= 0 && a_target.minLevel <= 1) {
				return a_target.list;
			}
			auto* mix = Made(mixes, std::format("{}|{:08X}|{:08X}", a_family, a_from->GetFormID(), a_target.list->GetFormID()));
			if (!mix) {
				logger::error("[Victims] {}: leveled list factory failed, {} gets the faction's list only", a_family, Forms::Label(a_from));
				return a_target.list;
			}
			std::vector<RE::LEVELED_OBJECT> entries;
			std::uint8_t                    flags = 0;  // only the entries of the highest level reached
			if (a_victims > 0) {
				const auto [a, b] = Ratio(a_victims);
				for (int i = 0; i < b; ++i) {
					entries.push_back({ a_from, 1, 1, 0, nullptr });
				}
				for (int i = 0; i < a; ++i) {
					entries.push_back({ a_target.list, 1, a_target.minLevel, 0, nullptr });
				}
				flags = RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel;
				logger::info("[Victims] {}: {} -> 0x{:08X}: {} in {} from the original, {} in {} from {} (from level {})", a_family, Forms::Named(a_from),
					mix->GetFormID(), b, a + b, a, a + b, Forms::Named(a_target.list), a_target.minLevel);
			} else {
				entries.push_back({ a_from, 1, 1, 0, nullptr });
				entries.push_back({ a_target.list, 1, a_target.minLevel, 0, nullptr });
				logger::info("[Victims] {}: {} -> 0x{:08X}: the original below level {}, then {}", a_family, Forms::Named(a_from), mix->GetFormID(),
					a_target.minLevel, Forms::Named(a_target.list));
			}
			Store(mix, entries, 0, flags, nullptr);
			return mix;
		}

		GateCtx FamilyCtx(const std::string& a_name, const Config::Family& a_family)
		{
			GateCtx ctx{ a_name, {}, {}, a_family.factionTier, FactionKeywords(a_family.factionKeywords), {} };
			for (const auto& ref : a_family.factionItems) {
				if (auto* form = Forms::Resolve(ref)) {
					ctx.items.insert(form->GetFormID());
				}
			}
			for (const auto& plugin : a_family.factionPlugins) {
				ctx.plugins.insert(Lower(plugin));
			}
			for (const auto& ref : a_family.ungated) {
				auto* form = Forms::Resolve(ref);
				if (auto* list = form ? form->As<RE::TESLevItem>() : nullptr) {
					ctx.ungated.insert(list);
				}
			}
			return ctx;
		}

		// Every faction piece a list can give, for Every Loot Counts' protection (§ 8).
		void CollectFactionPieces(RE::TESLevItem* a_list, const GateCtx& a_ctx, std::unordered_set<RE::TESLevItem*>& a_visited, std::set<RE::FormID>& a_out,
			std::uint32_t a_depth = 0)
		{
			if (!a_list || a_depth > 16 || !a_visited.insert(a_list).second) {
				return;
			}
			for (const auto& e : a_list->entries) {
				if (auto* sub = e.form ? e.form->As<RE::TESLevItem>() : nullptr) {
					CollectFactionPieces(sub, a_ctx, a_visited, a_out, a_depth + 1);
				} else if (e.form && IsFactionPiece(e.form, a_ctx)) {
					a_out.insert(e.form->GetFormID());
				}
			}
		}

		// --- Filtered enchanted lists (design sheet § 9.6) ---

		// The faction's enchanted pieces a list can give, each at the first level it comes at.
		void CollectEnchanted(RE::TESLevItem* a_list, std::uint16_t a_level, const GateCtx& a_ctx, std::unordered_map<RE::TESLevItem*, std::uint16_t>& a_seen,
			std::map<RE::FormID, std::pair<RE::TESForm*, std::uint16_t>>& a_found, std::uint32_t a_depth = 0)
		{
			if (!a_list || a_depth > 16) {
				return;
			}
			if (auto it = a_seen.find(a_list); it != a_seen.end() && it->second <= a_level) {
				return;
			}
			a_seen[a_list] = a_level;
			for (const auto& e : a_list->entries) {
				if (!e.form) {
					continue;
				}
				const auto level = (std::max)(a_level, e.level);
				if (auto* sub = e.form->As<RE::TESLevItem>()) {
					CollectEnchanted(sub, level, a_ctx, a_seen, a_found, a_depth + 1);
				} else if (IsEnchanted(e.form) && IsFactionPiece(e.form, a_ctx)) {
					auto [it, added] = a_found.try_emplace(e.form->GetFormID(), e.form, level);
					if (!added) {
						it->second.second = (std::min)(it->second.second, level);
					}
				}
			}
		}

		void FillEnchanted(const Config& a_config)
		{
			// "*" walks every list of the load order once per faction.
			std::map<std::string, std::map<RE::FormID, std::pair<RE::TESForm*, std::uint16_t>>> everyList;
			std::uint32_t                                                                       everyCount = 0;
			for (const auto& [name, spec] : a_config.created) {
				if (spec.enchantedFrom.empty()) {
					continue;
				}
				auto mine = made.find(name);
				if (mine == made.end() || !mine->second || targets[name] != mine->second) {
					continue;
				}
				auto family = std::ranges::find(a_config.families, spec.faction, &std::pair<std::string, Config::Family>::first);
				std::map<RE::FormID, std::pair<RE::TESForm*, std::uint16_t>> found;
				std::uint32_t                                                 lists = 0;
				std::vector<RE::TESLevItem*>                                  sources;
				if (family == a_config.families.end()) {
					logger::warn("[Enchanted] @{}: family \"{}\" unknown or disabled", name, spec.faction);
				} else {
					const auto                                  ctx = FamilyCtx(family->first, family->second);
					std::unordered_map<RE::TESLevItem*, std::uint16_t> seen;
					for (const auto& ref : spec.enchantedFrom) {
						if (ref == "*") {
							// Every leveled list of the load order: mods' lists that the game's enchanted lists
							// never reach (Madmen, Forsworn Fashion). Each piece at its level in its own list.
							auto [cached, fresh] = everyList.try_emplace(spec.faction);
							if (fresh) {
								everyCount = 0;
								for (auto* any : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESLevItem>()) {
									if (!any) {
										continue;
									}
									++everyCount;
									for (const auto& e : any->entries) {
										if (e.form && !e.form->Is(RE::FormType::LeveledItem) && IsEnchanted(e.form) && IsFactionPiece(e.form, ctx)) {
											auto [it, added] = cached->second.try_emplace(e.form->GetFormID(), e.form, e.level);
											if (!added) {
												it->second.second = (std::min)(it->second.second, e.level);
											}
										}
									}
								}
							}
							lists += everyCount;
							for (const auto& [id, piece] : cached->second) {
								auto [it, added] = found.try_emplace(id, piece);
								if (!added) {
									it->second.second = (std::min)(it->second.second, piece.second);
								}
							}
						} else if (auto* list = ResolveList(ref)) {
							++lists;
							sources.push_back(list);
							CollectEnchanted(list, 1, ctx, seen, found);
						} else {
							logger::debug("[Enchanted] @{}: {} not loaded, skipped", name, ref);
						}
					}
				}
				std::vector<RE::LEVELED_OBJECT> entries;
				for (const auto& [id, piece] : found) {
					// Armor means light or heavy armor and shields: no robes or jewelry (Madmen's enchanted robes).
					auto*      weap = piece.first->As<RE::TESObjectWEAP>();
					auto*      arm = piece.first->As<RE::TESObjectARMO>();
					const bool isArmor = arm && (arm->IsHeavyArmor() || arm->IsLightArmor() || arm->IsShield());
					if ((spec.pieces == "weapons" && (!weap || weap->IsStaff())) || (spec.pieces == "armor" && !isArmor)) {
						continue;
					}
					entries.push_back({ piece.first, 1, piece.second, 0, nullptr });
				}
				std::ranges::stable_sort(entries, {}, &RE::LEVELED_OBJECT::level);
				const auto total = entries.size();
				const auto first = total ? entries.front().level : std::uint16_t{ 1 };
				std::string sample;
				for (std::size_t i = 0; i < total && i < 4; ++i) {
					sample += std::format("{}{} (lvl {})", i ? " ; " : "", Forms::Named(entries[i].form), entries[i].level);
				}
				if (total > 255) {
					// A leveled list holds 255 entries: dealt in turn into sub-lists of the same make-up.
					const auto                              parts = (total + 254) / 255;
					std::vector<RE::LEVELED_OBJECT>         top;
					for (std::size_t c = 0; c < parts; ++c) {
						std::vector<RE::LEVELED_OBJECT> chunk;
						for (std::size_t i = c; i < total; i += parts) {
							chunk.push_back(entries[i]);
						}
						auto* sub = Made(enchantedChunks, std::format("{}|{}", name, c));
						if (!sub) {
							continue;
						}
						const auto level = chunk.front().level;
						Store(sub, chunk, 0, RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel, nullptr);
						top.push_back({ sub, 1, level, 0, nullptr });
					}
					entries = std::move(top);
				}
				if (entries.empty()) {
					// Nothing of the faction (imperial enchanted armor is in no list): the game's lists stay,
					// so that the lists holding this one do not lose their enchanted gear.
					if (auto* fallback = ResolveList(spec.fallback)) {
						sources.assign(1, fallback);
					}
					for (auto* source : sources) {
						entries.push_back({ source, 1, 1, 0, nullptr });
					}
					Store(mine->second, entries, spec.chanceNone, RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel, nullptr);
					logger::info("[Enchanted] @{}: no enchanted piece of {} in {} lists, keeps {}", name, spec.faction, lists, [&] {
						std::string text;
						for (const auto& e : entries) {
							text += std::format("{}{}", text.empty() ? "" : " ; ", Forms::Label(e.form));
						}
						return text.empty() ? "nothing"s : text;
					}());
					continue;
				}
				Store(mine->second, entries, spec.chanceNone, RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel, nullptr);
				logger::info("[Enchanted] @{} 0x{:08X}: {} enchanted pieces of {} from {} lists{}, first level {}: {}…", name, mine->second->GetFormID(),
					total, spec.faction, lists, total > 255 ? std::format(" (in {} sub-lists)", entries.size()) : ""s, first, sample);
			}
		}

		void ApplyFamily(const std::string& a_name, const Config::Family& a_family)
		{
			const char* name = a_name.c_str();
			auto&       report = reports.emplace_back();
			report.family = a_name;

			const auto ctx = FamilyCtx(a_name, a_family);
			std::unordered_map<RE::TESLevItem*, Gated> gateCache;

			// Generic list -> faction list. A missing plugin only drops its own forms.
			std::vector<std::pair<RE::TESLevItem*, std::vector<RE::TESForm*>>> bySource;  // faction list -> its sources, in config order
			std::unordered_set<RE::TESForm*>                                   noVictims;  // sources whose replacement says "victims": false
			for (const auto& rep : a_family.replace) {
				auto* toList = Target(rep.to);
				if (!toList) {
					logger::warn("[Swap] {}: target {} not found or not a leveled list, its {} sources are skipped", name, rep.to, rep.from.size());
					continue;
				}
				auto it = std::ranges::find(bySource, toList, &decltype(bySource)::value_type::first);
				auto& sources = it != bySource.end() ? it->second : bySource.emplace_back(toList, std::vector<RE::TESForm*>{}).second;
				for (const auto& ref : rep.from) {
					if (auto* from = Forms::Resolve(ref)) {
						sources.push_back(from);
						if (!rep.victims) {
							noVictims.insert(from);
						}
					} else {
						logger::debug("[Swap] {}: source {} not loaded, skipped", name, ref);
					}
				}
			}

			// Faction weapons that mods put in the generic lists: the faction list is copied with them.
			const auto keywords = FactionKeywords(a_family.factionKeywords);
			std::unordered_map<RE::TESForm*, RE::TESLevItem*> table;
			std::unordered_set<RE::TESLevItem*>               targetsSet;
			std::unordered_set<RE::TESLevItem*>               protectedVisited;
			std::set<RE::FormID>                              protectedSet;  // faction pieces the targets can give
			for (auto& [toList, sources] : bySource) {
				targetsSet.insert(toList);
				auto* target = keywords.empty() ? toList : WithFactionWeapons(a_name, toList, sources, keywords, report.factionWeapons);
				targetsSet.insert(target);
				// Raised to the tier gate, then mixed with the original (victims' share, or below the first level).
				const auto gated = GatedCopy(target, ctx, gateCache);
				if (!gated.list) {
					logger::warn("[Gate] {}: {} gives nothing once gated, its sources are kept", name, Forms::Label(target));
					continue;
				}
				targetsSet.insert(gated.list);
				CollectFactionPieces(gated.list, ctx, protectedVisited, protectedSet);
				for (auto* from : sources) {
					auto* swapTo = Mix(a_name, from, gated, noVictims.contains(from) ? 0 : a_family.victims);
					targetsSet.insert(swapTo);
					table[from] = swapTo;
				}
			}

			// 1. The family's lists: the configured ones.
			std::vector<RE::TESLevItem*>        lists;
			std::unordered_set<RE::TESLevItem*> inFamily;
			for (const auto& ref : a_family.lists) {
				auto* form = Forms::Resolve(ref);
				if (auto* list = form ? form->As<RE::TESLevItem>() : nullptr; list && inFamily.insert(list).second) {
					lists.push_back(list);
				}
			}
			const auto configuredLists = lists.size();

			// 2. Its chests: the configured ones, and every chest that holds one of its lists directly
			// (other mods' places reuse the faction chests).
			std::vector<RE::TESObjectCONT*>        chests;
			std::unordered_set<RE::TESObjectCONT*> chestSet;
			for (const auto& ref : a_family.containers) {
				auto* form = Forms::Resolve(ref);
				if (auto* chest = form ? form->As<RE::TESObjectCONT>() : nullptr; chest && chestSet.insert(chest).second) {
					chests.push_back(chest);
				}
			}
			const auto configuredChests = chests.size();
			if (a_family.autoChests) {
				for (std::size_t l = 0; l < configuredLists; ++l) {
					if (auto it = users.find(lists[l]); it != users.end()) {
						for (auto* chest : it->second.chests) {
							if (chestSet.insert(chest).second) {
								chests.push_back(chest);
							}
						}
					}
				}
			}

			// 3. Mod sub-lists used only by the family's lists and chests, that hold generic lists
			// themselves A list shared with the rest of the world
			// is never touched.
			if (a_family.autoSublists) {
				for (bool grew = true; grew;) {
					grew = false;
					for (std::size_t l = 0; l < lists.size(); ++l) {
						for (std::uint32_t e = 0; e < lists[l]->entries.size(); ++e) {
							auto* form = lists[l]->entries[e].form;
							auto* sub = form ? form->As<RE::TESLevItem>() : nullptr;
							if (!sub || inFamily.contains(sub) || table.contains(sub) || targetsSet.contains(sub)) {
								continue;
							}
							const bool holdsGeneric = std::ranges::any_of(sub->entries, [&](const auto& a_e) { return a_e.form && table.contains(a_e.form); });
							if (!holdsGeneric) {
								continue;
							}
							const auto it = users.find(sub);
							const bool exclusive = it != users.end() && !it->second.world &&
							                       std::ranges::all_of(it->second.lists, [&](auto* p) { return inFamily.contains(p) || allFamilyLists.contains(p); }) &&
							                       std::ranges::all_of(it->second.chests, [&](auto* c) { return chestSet.contains(c); });
							if (!exclusive) {
								if (report.sharedSublists.insert(sub).second) {
									logger::info("[Swap] {}: sub-list {} holds generic lists but is shared with the rest of the world: kept", name,
										Forms::Label(sub));
								}
								continue;
							}
							inFamily.insert(sub);
							allFamilyLists.insert(sub);
							lists.push_back(sub);
							grew = true;
						}
					}
				}
			}

			// 4. Swap. What a loot overhaul of "yield_to" edits stays as it made it.
			for (std::size_t l = 0; l < lists.size(); ++l) {
				if (const auto owner = Forms::EditedBy(lists[l], yieldTo); !owner.empty()) {
					logger::info("[Swap] {} list {} left to {}", name, Forms::Label(lists[l]), owner);
					continue;
				}
				report.entries += SwapList(name, lists[l], table, l < configuredLists ? "" : "found ");
			}
			for (auto* chest : chests) {
				if (const auto owner = Forms::EditedBy(chest, yieldTo); !owner.empty()) {
					logger::info("[Swap] {} chest {} left to {}", name, Forms::Named(chest), owner);
					continue;
				}
				report.chestEntries += SwapChest(name, chest, table);
			}
			report.lists = static_cast<std::uint32_t>(lists.size());
			report.foundLists = static_cast<std::uint32_t>(lists.size() - configuredLists);
			report.chests = chests;
			report.familyLists = lists;
			report.foundChests = static_cast<std::uint32_t>(chests.size() - configuredChests);
			report.applied = !dryRun;
			for (auto* kw : ctx.keywords) {
				report.keywords.push_back(kw->GetFormID());
			}
			report.protectedItems.assign(protectedSet.begin(), protectedSet.end());
			logger::info("[Swap] {}: {} entries replaced in {} lists ({} found), {} in {} chests ({} found)", name, report.entries, report.lists,
				report.foundLists, report.chestEntries, report.chests.size(), report.foundChests);
		}

		// The chests of the applied families and what they protect, to Every Loot Counts (§ 8).
		void SendFactions()
		{
			// Only once Every Loot Counts has spoken (its tiers): it listens then, and nothing is sent to a
			// version that would not read it. Its tiers make BannerLoot apply again, which sends this.
			if (!elcReceived) {
				// Without Every Loot Counts there is nobody to tell: no line in the log.
				if (REX::W32::GetModuleHandleW(L"EveryLootCounts.dll")) {
					logger::info("[ELC] no tiers from Every Loot Counts yet: protected chests not sent");
				}
				return;
			}
			auto*         messaging = SKSE::GetMessagingInterface();
			std::uint32_t chests = 0;
			for (const auto& report : reports) {
				if (report.applied) {
					chests += static_cast<std::uint32_t>(report.chests.size());
				}
			}
			Series::FactionBegin begin{ 1, chests };
			messaging->Dispatch(Series::kFactionBegin, &begin, sizeof(begin), "EveryLootCounts");
			std::uint32_t        sent = 0;
			std::string          text;
			for (const auto& report : reports) {
				if (!report.applied) {
					continue;
				}
				for (auto* chest : report.chests) {
					std::vector<std::byte> data(sizeof(Series::FactionChest) + sizeof(RE::FormID) * (report.keywords.size() + report.protectedItems.size()));
					Series::FactionChest   head;
					head.chest = chest->GetFormID();
					std::strncpy(head.family, report.family.c_str(), sizeof(head.family) - 1);
					head.keywords = static_cast<std::uint32_t>(report.keywords.size());
					head.items = static_cast<std::uint32_t>(report.protectedItems.size());
					std::memcpy(data.data(), &head, sizeof(head));
					auto* ids = reinterpret_cast<RE::FormID*>(data.data() + sizeof(head));
					std::ranges::copy(report.keywords, ids);
					std::ranges::copy(report.protectedItems, ids + report.keywords.size());
					messaging->Dispatch(Series::kFactionChest, data.data(), static_cast<std::uint32_t>(data.size()), "EveryLootCounts");
					++sent;
				}
				text += std::format("{}{} {} chests / {} keywords / {} pieces", text.empty() ? "" : ", ", report.family, report.chests.size(),
					report.keywords.size(), report.protectedItems.size());
			}
			Series::FactionEnd end{ 1, sent };
			messaging->Dispatch(Series::kFactionEnd, &end, sizeof(end), "EveryLootCounts");
			logger::info("[ELC] protected chests sent to Every Loot Counts: {}",
				text.empty() ? "none"s : text);
		}
	}

	const std::vector<Report>& Reports()
	{
		return reports;
	}

	void Apply(const Config& a_config)
	{
		Restore();
		// Tier gate: levels and material keywords (EditorID) of the config, same defaults as Every Loot Counts.
		yieldTo.clear();
		for (const auto& plugin : a_config.yieldTo) {
			if (Loaded(plugin)) {
				yieldTo.push_back(plugin);
			}
		}
		if (!yieldTo.empty()) {
			logger::info("[Swap] loaded loot overhauls that win over BannerLoot: {} (the lists and chests they edit are left to them)", [&] {
				std::string text;
				for (const auto& p : yieldTo) {
					text += text.empty() ? p : ", " + p;
				}
				return text;
			}());
		}
		gateOn = a_config.tiers.gate;
		gateLevels = elcReceived ? elcLevels : a_config.tiers.levels;
		gateRanks.clear();
		if (gateOn) {
			std::unordered_map<std::string, RE::BGSKeyword*> byEdid;
			for (auto* kw : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::BGSKeyword>()) {
				if (const char* edid = kw ? kw->GetFormEditorID() : nullptr; edid && *edid) {
					byEdid.emplace(edid, kw);
				}
			}
			for (const auto& [edid, tier] : a_config.tiers.ranks) {
				if (auto it = byEdid.find(edid); it != byEdid.end()) {
					gateRanks.emplace_back(it->second, tier);
				}
			}
			const auto levels = [&] {
				std::string text;
				for (std::size_t i = 0; i < gateLevels.size(); ++i) {
					text += std::format("{}P{} {}", i ? ", " : "", i + 1, gateLevels[i]);
				}
				return text;
			}();
			if (elcReceived) {
				logger::info("[Gate] on, tiers from ELC: levels {}, {} pieces classified by Every Loot Counts", levels, elcTiers.size());
			} else {
				logger::info("[Gate] on, tiers by default (Every Loot Counts has sent none): levels {}, {} of {} material keywords found", levels,
					gateRanks.size(), a_config.tiers.ranks.size());
			}
		} else {
			logger::info("[Gate] off: the faction lists keep Bethesda's levels");
		}
		BuildCreated(a_config);
		FillEnchanted(a_config);
		BuildUsers();
		reports.clear();
		allFamilyLists.clear();
		for (const auto& [name, family] : a_config.families) {
			for (const auto& ref : family.lists) {
				auto* form = Forms::Resolve(ref);
				if (auto* list = form ? form->As<RE::TESLevItem>() : nullptr) {
					allFamilyLists.insert(list);
				}
			}
		}
		for (const auto& [name, family] : a_config.families) {
			dryRun = !family.apply.value_or(a_config.apply);
			ApplyFamily(name, family);
		}
		appliedOnce = true;
		SendFactions();
	}

	void OnLootMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg || a_msg->type != Series::kTiers || !a_msg->data || a_msg->dataLen < sizeof(Series::Tiers)) {
			return;
		}
		const auto* head = static_cast<const Series::Tiers*>(a_msg->data);
		if (head->version != 1 || a_msg->dataLen < sizeof(Series::Tiers) + sizeof(Series::TierEntry) * static_cast<std::size_t>(head->count)) {
			logger::warn("[ELC] tiers message of an unknown version or size, ignored: the default tiers stay");
			return;
		}
		const auto* entries = reinterpret_cast<const Series::TierEntry*>(static_cast<const std::byte*>(a_msg->data) + sizeof(Series::Tiers));
		elcTiers.clear();
		for (std::uint32_t i = 0; i < head->count; ++i) {
			if (entries[i].tier >= 1 && entries[i].tier <= 8) {
				elcTiers[entries[i].form] = static_cast<int>(entries[i].tier);
			}
		}
		elcLevels.assign(std::begin(head->levels), std::end(head->levels));
		for (auto& level : elcLevels) {
			level = (std::max)(level, std::uint16_t{ 1 });
		}
		elcReceived = true;
		logger::info("[ELC] tiers received: {} pieces{}", elcTiers.size(), appliedOnce ? ", applying again with them" : ", used by the first application");
		if (appliedOnce) {
			Apply(Config::Load());
		}
	}
}
