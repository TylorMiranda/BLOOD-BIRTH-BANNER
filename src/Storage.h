#pragma once

#include "Core/Identity.h"

namespace BBB::Storage
{
	// Ties the identity to the SKSE save data.
	void Register();

	// Sets the identity for good. The first bloodline must match the race the player character has now. An empty result means it worked.
	std::vector<Core::Problem> Confirm(const Core::Choices& a_choices);

	[[nodiscard]] std::optional<Core::Identity> Get();
	[[nodiscard]] bool                          IsUnreadable();

	// Editor ID of the race the player character has now. Empty before there is a character.
	[[nodiscard]] std::string PlayerRace();
}
