#include "Data.h"

#include "Core/ModRaces.h"

#include <filesystem>

namespace BBB::Data
{
	namespace
	{
		constexpr auto kFolder = "Data/SKSE/Plugins/BloodBirthBanner/"sv;

		Core::Catalog catalog;
		bool          usable = false;
		bool          testCommands = false;

		template <class F>
		bool Read(std::string_view a_name, F&& a_load)
		{
			const auto    path = std::string(kFolder) + std::string(a_name);
			std::ifstream file{ path };
			if (!file) {
				REX::ERROR("{} is missing. Reinstall the mod.", path);
				return false;
			}
			try {
				a_load(file);
				return true;
			} catch (const std::exception& e) {
				REX::ERROR("{} could not be read: {}", path, e.what());
				return false;
			}
		}
	}

	bool Load()
	{
		bool ok = Read("species.json"sv, [](std::istream& f) { catalog.LoadSpecies(f); });
		ok &= Read("bloodlines.json"sv, [](std::istream& f) { catalog.LoadBloodlines(f); });
		ok &= Read("birthplaces.json"sv, [](std::istream& f) { Core::Catalog::LoadOptions(f, catalog.birthplaces); });
		ok &= Read("banners.json"sv, [](std::istream& f) { Core::Catalog::LoadOptions(f, catalog.banners); });
		ok &= Read("backgrounds.json"sv, [](std::istream& f) { Core::Catalog::LoadOptions(f, catalog.backgrounds); });
		Read("settings.json"sv, [](std::istream& f) { testCommands = nlohmann::json::parse(f).value("testCommands", false); });

		if (ok) {
			for (const auto& problem : catalog.Check()) {
				REX::ERROR("Data problem: {}", problem);
				ok = false;
			}
		}
		usable = ok;
		REX::INFO("Options: {} species, {} bloodlines, {} birthplaces, {} banners, {} backgrounds, usable: {}",
			catalog.species.size(), catalog.bloodlines.size(), catalog.birthplaces.size(),
			catalog.banners.size(), catalog.backgrounds.size(), usable);
		return usable;
	}

	void AddModRaces()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!usable || !data) {
			return;
		}

		std::vector<Core::RaceRule> rules;
		std::error_code             error;
		std::vector<std::string>    files;
		const auto                  folder = std::string(kFolder) + "compat";
		for (std::filesystem::directory_iterator it{ folder, error }, end; !error && it != end; it.increment(error)) {
			if (it->path().extension() == L".json") {
				// A name outside the system code page cannot be converted; skip it instead of failing.
				try {
					files.push_back("compat/" + it->path().filename().string());
				} catch (const std::exception&) {
					REX::WARN("Skipped a compatibility file with an unreadable name");
				}
			}
		}
		std::ranges::sort(files);
		for (const auto& file : files) {
			Read(file, [&](std::istream& f) { Core::LoadRaceRules(f, rules); });
		}

		// The same test character creation uses to list a race.
		std::vector<Core::ModRace> races;
		for (const auto* race : data->GetFormArray<RE::TESRace>()) {
			if (!race || !race->GetPlayable() || race->data.flags.any(RE::RACE_DATA::Flag::kChild)) {
				continue;
			}
			const auto* file = race->GetFile(0);
			const auto* editorID = race->GetFormEditorID();
			const auto* name = race->GetFullName();
			if (!file || !editorID || !*editorID) {
				REX::WARN("Skipped race {:08X}, which has no editor ID", race->GetFormID());
				continue;
			}
			races.push_back({ std::string(file->GetFilename()), editorID, name ? name : "" });
		}

		auto       extended = catalog;
		const auto notes = Core::AddModRaces(extended, std::move(races), rules);
		for (const auto& note : notes) {
			REX::INFO("Races: {}", note);
		}
		const auto problems = extended.Check();
		for (const auto& problem : problems) {
			REX::ERROR("Data problem with modded races: {}", problem);
		}
		if (problems.empty()) {
			catalog = std::move(extended);
		}
		REX::INFO("{} species and {} bloodlines available", catalog.species.size(), catalog.bloodlines.size());
	}

	const Core::Catalog& Options() { return catalog; }
	bool                 IsUsable() { return usable; }
	bool                 TestCommands() { return testCommands; }
}
