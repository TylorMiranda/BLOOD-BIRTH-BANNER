#pragma once

#include "Core/Catalog.h"

namespace BBB::Data
{
	// Reads the options from Data/SKSE/Plugins/BloodBirthBanner. False if they are missing or broken.
	bool Load();

	[[nodiscard]] const Core::Catalog& Options();
	[[nodiscard]] bool                 IsUsable();
	[[nodiscard]] bool                 TestCommands();
}
