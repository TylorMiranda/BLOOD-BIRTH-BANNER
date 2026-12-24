#pragma once

#include "Core/Catalog.h"

#include <cctype>

// Playable races added by other mods. Each becomes a bloodline. Unless a compatibility file
// says otherwise, it is also its own species, since nothing in a race record says what it is kin to.
namespace BBB::Core
{
	struct ModRace
	{
		std::string plugin;    // the plugin that adds it
		std::string editorID;
		std::string name;

		// Written to saves. Independent of load order.
		[[nodiscard]] std::string Id() const { return plugin + "|" + editorID; }
	};

	// One entry of a compatibility file.
	struct RaceRule
	{
		std::string              race;  // "Plugin.esp|EditorID"
		bool                     hide{ false };
		std::string              name;       // replaces the race's own name
		std::string              species;    // an existing species to join
		std::vector<std::string> mixesWith;  // for a race that stays its own species
	};

	namespace detail
	{
		[[nodiscard]] inline std::string Lower(std::string_view a_text)
		{
			std::string result(a_text);
			for (auto& c : result) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return result;
		}
	}

	// Throws std::exception on malformed input.
	inline void LoadRaceRules(std::istream& a_in, std::vector<RaceRule>& a_out)
	{
		const auto json = nlohmann::json::parse(a_in);
		if (!json.is_array()) {
			throw std::runtime_error("expected a list");
		}
		std::vector<RaceRule> rules;
		for (const auto& e : json) {
			rules.push_back({ e.at("race").get<std::string>(), e.value("hide", false), e.value("name", std::string{}),
				e.value("species", std::string{}), e.value("mixesWith", std::vector<std::string>{}) });
		}
		a_out.insert(a_out.end(), rules.begin(), rules.end());
	}

	// Adds the races to the catalog and returns what is worth logging.
	inline std::vector<std::string> AddModRaces(Catalog& a_catalog, std::vector<ModRace> a_races, const std::vector<RaceRule>& a_rules)
	{
		using detail::Lower;

		std::vector<std::string> notes;
		std::vector<std::string> known;
		for (const auto& b : a_catalog.bloodlines) {
			known.push_back(Lower(b.race));
		}
		for (const auto& r : a_races) {
			known.push_back(Lower(r.editorID));
		}
		const auto builtIn = a_catalog.bloodlines.size();

		// Same order for everyone, whatever the load order.
		std::ranges::sort(a_races, {}, [](const ModRace& r) { return std::pair(Lower(r.name), Lower(r.Id())); });

		struct Mix
		{
			std::string species;
			std::string other;
		};
		std::vector<Mix> mixes;

		for (const auto& r : a_races) {
			const auto id = r.Id();
			const auto editorID = Lower(r.editorID);

			// Already covered by a built-in bloodline.
			if (std::find(known.begin(), known.begin() + static_cast<std::ptrdiff_t>(builtIn), editorID) != known.begin() + static_cast<std::ptrdiff_t>(builtIn)) {
				continue;
			}
			if (Catalog::Find(a_catalog.bloodlines, id)) {
				continue;
			}
			// FooRaceVampire is what FooRace turns into, not something to be born as.
			if (editorID.ends_with("vampire") && std::ranges::find(known, editorID.substr(0, editorID.size() - 7)) != known.end()) {
				notes.push_back("skipped " + id + ", the vampire form of another race");
				continue;
			}

			// The last matching rule wins.
			const RaceRule* rule = nullptr;
			for (const auto& candidate : a_rules) {
				if (Lower(candidate.race) == Lower(id)) {
					rule = &candidate;
				}
			}
			if (rule && rule->hide) {
				notes.push_back("hidden " + id);
				continue;
			}

			auto name = rule && !rule->name.empty() ? rule->name : r.name.empty() ? r.editorID : r.name;
			if (std::ranges::find(a_catalog.bloodlines, name, &Bloodline::name) != a_catalog.bloodlines.end() ||
				std::ranges::find(a_catalog.species, name, &Species::name) != a_catalog.species.end()) {
				name += " (" + r.plugin + ")";
			}

			auto species = id;
			if (rule && !rule->species.empty()) {
				if (Catalog::Find(a_catalog.species, rule->species)) {
					species = rule->species;
				} else {
					notes.push_back("the rule for " + id + " names unknown species '" + rule->species + "', so it stays its own species");
				}
			}
			if (species == id) {
				a_catalog.species.push_back({ id, name, { id } });
				if (rule) {
					for (const auto& other : rule->mixesWith) {
						mixes.push_back({ id, other });
					}
				}
			}
			a_catalog.bloodlines.push_back({ id, name, species, r.editorID });
			notes.push_back("added " + name + " from " + id + (species == id ? ", its own species" : ", species " + species));
		}

		// Mixing always goes both ways.
		for (const auto& mix : mixes) {
			const auto one = std::ranges::find(a_catalog.species, mix.species, &Species::id);
			const auto two = std::ranges::find(a_catalog.species, mix.other, &Species::id);
			if (two == a_catalog.species.end()) {
				notes.push_back("the rule for " + mix.species + " mixes with unknown species '" + mix.other + "', ignored");
				continue;
			}
			const auto add = [](Species& a_to, const std::string& a_id) {
				if (std::ranges::find(a_to.mixesWith, a_id) == a_to.mixesWith.end()) {
					a_to.mixesWith.push_back(a_id);
				}
			};
			add(*one, two->id);
			add(*two, one->id);
		}
		return notes;
	}
}
