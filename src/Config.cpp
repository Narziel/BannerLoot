// SPDX-License-Identifier: GPL-3.0-or-later
// BannerLoot — Copyright (C) 2026 narziel. See COPYING.

#include "Config.h"

namespace
{
	const std::filesystem::path kFile{ "Data/SKSE/Plugins/BannerLoot/BannerLoot.json" };

	std::vector<std::string> Strings(const nlohmann::ordered_json& a_json, const char* a_key)
	{
		std::vector<std::string> out;
		if (auto it = a_json.find(a_key); it != a_json.end() && it->is_array()) {
			for (const auto& v : *it) {
				if (v.is_string()) {
					out.push_back(v.get<std::string>());
				}
			}
		}
		return out;
	}

	Config::Family ReadFamily(const nlohmann::ordered_json& a_json)
	{
		Config::Family family;
		family.lists = Strings(a_json, "lists");
		family.containers = Strings(a_json, "containers");
		family.autoChests = a_json.value("auto_chests", true);
		family.autoSublists = a_json.value("auto_sublists", true);
		family.factionKeywords = Strings(a_json, "faction_keywords");
		family.factionItems = Strings(a_json, "faction_items");
		family.factionPlugins = Strings(a_json, "faction_plugins");
		family.factionTier = std::clamp(a_json.value("faction_tier", 0), 0, 8);
		family.victims = std::clamp(a_json.value("victims", 0), 0, 100);
		family.ungated = Strings(a_json, "ungated");
		if (auto it = a_json.find("apply"); it != a_json.end() && it->is_boolean()) {
			family.apply = it->get<bool>();
		}
		if (auto rep = a_json.find("replace"); rep != a_json.end() && rep->is_array()) {
			for (const auto& r : *rep) {
				if (!r.is_object() || !r.contains("to") || !r["to"].is_string()) {
					continue;
				}
				family.replace.push_back({ r["to"].get<std::string>(), Strings(r, "from"), r.value("victims", true) });
			}
		}
		return family;
	}
}

Config Config::Load()
{
	Config        cfg;
	std::ifstream file(kFile);
	if (!file) {
		logger::warn("[Config] {} not found: nothing will be replaced", kFile.string());
		return cfg;
	}
	try {
		const auto json = nlohmann::ordered_json::parse(file, nullptr, true, true);  // comments allowed
		// "off", "summary" or "full" (true / false accepted: full / off).
		if (auto it = json.find("survey"); it != json.end()) {
			if (it->is_boolean()) {
				cfg.survey = it->get<bool>() ? Config::Survey::kFull : Config::Survey::kOff;
			} else if (it->is_string()) {
				const auto mode = it->get<std::string>();
				cfg.survey = mode == "off" ? Config::Survey::kOff : mode == "full" ? Config::Survey::kFull : Config::Survey::kSummary;
			}
		}
		cfg.apply = json.value("apply", false);
		cfg.yieldTo = Strings(json, "yield_to");
		if (auto it = json.find("tiers"); it != json.end() && it->is_object()) {
			cfg.tiers.gate = it->value("gate", true);
			if (auto lv = it->find("levels"); lv != it->end() && lv->is_array() && lv->size() == 8) {
				cfg.tiers.levels.clear();
				for (const auto& v : *lv) {
					cfg.tiers.levels.push_back(static_cast<std::uint16_t>(std::clamp(v.is_number_integer() ? v.get<int>() : 1, 1, 255)));
				}
			}
			if (auto rk = it->find("ranks"); rk != it->end() && rk->is_object()) {
				for (const auto& [tier, keywords] : rk->items()) {
					const int t = std::atoi(tier.c_str());
					if (t < 1 || t > 8 || !keywords.is_array()) {
						continue;
					}
					for (const auto& kw : keywords) {
						if (kw.is_string()) {
							cfg.tiers.ranks.emplace_back(kw.get<std::string>(), t);
						}
					}
				}
			}
		}
		if (auto it = json.find("created_lists"); it != json.end() && it->is_object()) {
			for (const auto& [name, value] : it->items()) {
				if (!value.is_object()) {
					continue;
				}
				Config::CreatedList list;
				if (auto items = value.find("items"); items != value.end() && items->is_array()) {
					for (const auto& item : *items) {
						if (item.is_string()) {
							list.items.push_back({ item.get<std::string>(), 1 });
						} else if (item.is_object() && item.contains("form") && item["form"].is_string()) {
							const auto level = item.value("level", 1);
							const auto count = item.value("count", 1);
							list.items.push_back({ item["form"].get<std::string>(), static_cast<std::uint16_t>(std::clamp(level, 1, 255)),
								Strings(item, "only_if"), Strings(item, "unless"), static_cast<std::uint16_t>(std::clamp(count, 1, 1000)) });
						}
					}
				}
				if (auto fb = value.find("fallback"); fb != value.end() && fb->is_string()) {
					list.fallback = fb->get<std::string>();
				}
				list.chanceNone = static_cast<std::int8_t>(std::clamp(value.value("chance_none", 0), 0, 100));
				list.highest = value.value("pick", "all"s) == "highest";
				if (auto ex = value.find("extends"); ex != value.end() && ex->is_string()) {
					list.extends = ex->get<std::string>();
				}
				list.enchantedFrom = Strings(value, "enchanted_from");
				list.faction = value.value("faction", ""s);
				list.pieces = value.value("pieces", ""s);
				cfg.created.emplace(name, std::move(list));
			}
			// "extends": the parent's pieces come first, the parent resolved first (chains allowed, a
			// loop or an unknown parent is ignored with a warning).
			std::set<std::string>                                  done;
			std::function<void(const std::string&, std::uint32_t)> resolve = [&](const std::string& a_name, std::uint32_t a_depth) {
				auto& list = cfg.created.at(a_name);
				if (done.contains(a_name) || list.extends.empty()) {
					done.insert(a_name);
					return;
				}
				auto parent = cfg.created.find(list.extends);
				if (parent == cfg.created.end() || a_depth > 8) {
					logger::warn("[Config] @{} extends @{}: unknown parent or a loop; ignored", a_name, list.extends);
					done.insert(a_name);
					return;
				}
				resolve(parent->first, a_depth + 1);
				list.items.insert(list.items.begin(), parent->second.items.begin(), parent->second.items.end());
				if (list.fallback.empty()) {
					list.fallback = parent->second.fallback;
				}
				done.insert(a_name);
			};
			for (const auto& [name, list] : cfg.created) {
				resolve(name, 0);
			}
		}
		// "families": { "falmer": {…}, "forsworn": {…}, … }, applied in the file's order.
		if (auto it = json.find("families"); it != json.end() && it->is_object()) {
			for (const auto& [name, value] : it->items()) {
				if (value.is_object() && value.value("enabled", true)) {
					cfg.families.emplace_back(name, ReadFamily(value));
				}
			}
		}
	} catch (const std::exception& e) {
		logger::error("[Config] {} is invalid ({}): nothing will be replaced", kFile.string(), e.what());
		return Config{};
	}
	std::string families;
	for (const auto& [name, family] : cfg.families) {
		families += std::format("{}{} {} lists / {} chests / {} replacements / victims {} % / {}", families.empty() ? "" : ", ", name, family.lists.size(),
			family.containers.size(), family.replace.size(), family.victims, family.apply.value_or(cfg.apply) ? "apply" : "dry run");
	}
	constexpr const char* kSurveyNames[] = { "off", "summary", "full" };
	logger::info("[Config] read: {}, survey {}, tier gate {} ({} material keywords), {} created lists; {}", cfg.apply ? "apply" : "DRY RUN (nothing changed)",
		kSurveyNames[static_cast<int>(cfg.survey)], cfg.tiers.gate ? "on" : "off", cfg.tiers.ranks.size(), cfg.created.size(), families.empty() ? "no family"s : families);
	return cfg;
}
