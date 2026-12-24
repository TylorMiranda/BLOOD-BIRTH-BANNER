#include "Data.h"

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

	const Core::Catalog& Options() { return catalog; }
	bool                 IsUsable() { return usable; }
	bool                 TestCommands() { return testCommands; }
}
