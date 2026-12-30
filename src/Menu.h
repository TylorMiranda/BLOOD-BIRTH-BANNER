#pragma once

namespace BBB::Menu
{
	// Adds the menu to the game. Call once the game's data is loaded.
	void Register();

	// Opens the menu if this character has no identity yet. Returns false, with a reason in the log, if it cannot.
	bool Open();

	// Drops half-finished answers. Call when another save or a new game starts.
	void Reset();
}
