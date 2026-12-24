#pragma once

#include <algorithm>
#include <cctype>
#include <istream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

// The selectable options, read from JSON. Saves store ids, so an id must never be renamed.
namespace BBB::Core
{
	struct Species
	{
		std::string              id;
		std::string              name;
		std::vector<std::string> mixesWith;  // species ids a second bloodline may come from
	};

	struct Bloodline
	{
		std::string id;
		std::string name;
		std::string species;
		std::string race;  // editor ID of the playable race it uses
	};

	// Birthplaces, banners and backgrounds: an option inside a named group.
	struct Option
	{
		std::string id;
		std::string name;
		std::string group;
		std::string region;  // hold, only used by birthplaces in Skyrim
	};

	// Editor IDs are not case sensitive.
	[[nodiscard]] inline bool SameEditorID(std::string_view a_left, std::string_view a_right)
	{
		return std::ranges::equal(a_left, a_right, [](char l, char r) {
			return std::tolower(static_cast<unsigned char>(l)) == std::tolower(static_cast<unsigned char>(r));
		});
	}

	class Catalog
	{
	public:
		std::vector<Species>   species;
		std::vector<Bloodline> bloodlines;
		std::vector<Option>    birthplaces;
		std::vector<Option>    banners;
		std::vector<Option>    backgrounds;

		template <class T>
		[[nodiscard]] static const T* Find(const std::vector<T>& a_list, std::string_view a_id)
		{
			const auto it = std::ranges::find(a_list, a_id, &T::id);
			return it != a_list.end() ? std::addressof(*it) : nullptr;
		}

		// The bloodlines a character of this race can have as their first.
		[[nodiscard]] std::vector<const Bloodline*> BloodlinesOf(std::string_view a_race) const
		{
			std::vector<const Bloodline*> result;
			for (const auto& b : bloodlines) {
				if (SameEditorID(b.race, a_race)) {
					result.push_back(std::addressof(b));
				}
			}
			return result;
		}

		// Each loader throws std::exception on malformed input.
		void LoadSpecies(std::istream& a_in)
		{
			for (const auto& e : Parse(a_in)) {
				species.push_back({ Text(e, "id"), Text(e, "name"), e.at("mixesWith").get<std::vector<std::string>>() });
			}
		}

		void LoadBloodlines(std::istream& a_in)
		{
			for (const auto& e : Parse(a_in)) {
				bloodlines.push_back({ Text(e, "id"), Text(e, "name"), Text(e, "species"), Text(e, "race") });
			}
		}

		static void LoadOptions(std::istream& a_in, std::vector<Option>& a_out)
		{
			for (const auto& e : Parse(a_in)) {
				a_out.push_back({ Text(e, "id"), Text(e, "name"), Text(e, "group"), e.value("region", std::string{}) });
			}
		}

		// Problems in the data itself. Empty means the catalog is usable.
		[[nodiscard]] std::vector<std::string> Check() const
		{
			std::vector<std::string> problems;
			CheckList(species, "species", problems);
			CheckList(bloodlines, "bloodlines", problems);
			CheckList(birthplaces, "birthplaces", problems);
			CheckList(banners, "banners", problems);
			CheckList(backgrounds, "backgrounds", problems);

			for (const auto& s : species) {
				for (const auto& other : s.mixesWith) {
					const auto* found = Find(species, other);
					if (!found) {
						problems.push_back("species '" + s.id + "' mixes with unknown species '" + other + "'");
					} else if (std::ranges::find(found->mixesWith, s.id) == found->mixesWith.end()) {
						problems.push_back("species '" + s.id + "' mixes with '" + other + "' but not the reverse");
					}
				}
				if (std::ranges::find(bloodlines, s.id, &Bloodline::species) == bloodlines.end()) {
					problems.push_back("species '" + s.id + "' has no bloodline");
				}
			}
			for (const auto& b : bloodlines) {
				if (!Find(species, b.species)) {
					problems.push_back("bloodline '" + b.id + "' has unknown species '" + b.species + "'");
				}
				if (b.race.empty()) {
					problems.push_back("bloodline '" + b.id + "' has no race");
				}
			}
			return problems;
		}

	private:
		[[nodiscard]] static std::string Text(const nlohmann::json& a_entry, const char* a_key)
		{
			return a_entry.at(a_key).get<std::string>();
		}

		[[nodiscard]] static nlohmann::json Parse(std::istream& a_in)
		{
			auto json = nlohmann::json::parse(a_in);
			if (!json.is_array()) {
				throw std::runtime_error("expected a list");
			}
			return json;
		}

		template <class T>
		static void CheckList(const std::vector<T>& a_list, std::string_view a_name, std::vector<std::string>& a_problems)
		{
			if (a_list.empty()) {
				a_problems.push_back(std::string(a_name) + " is empty");
			}
			std::map<std::string_view, int> seen;
			for (const auto& e : a_list) {
				if (e.id.empty() || e.id.size() > 512 || e.name.empty()) {
					a_problems.push_back(std::string(a_name) + " has an entry with a bad id or no name: '" + e.id + "'");
				}
				if (++seen[e.id] == 2) {
					a_problems.push_back(std::string(a_name) + " lists '" + e.id + "' more than once");
				}
			}
		}
	};
}
