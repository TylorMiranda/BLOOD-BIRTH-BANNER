#pragma once

#include "Core/Catalog.h"

namespace BBB::Data
{
	// Reads the options from Data/SKSE/Plugins/BloodBirthBanner. False if they are missing or broken.
	bool Load();

	// Adds the playable races of the other installed mods. Call once the game's data is loaded.
	void AddModRaces();

	[[nodiscard]] const Core::Catalog& Options();
	[[nodiscard]] bool                 IsUsable();
	[[nodiscard]] bool                 TestCommands();
}
