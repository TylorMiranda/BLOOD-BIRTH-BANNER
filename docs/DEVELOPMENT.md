# Development notes

## Layout

- `src/Core`: the identity rules. No game code, so they are tested on any machine.
- `src`: the SKSE plugin. Loads the options, stores the identity in the SKSE save data, adds console commands.
- `data`: installed as is. The options are JSON lists.

## Options

- Add an option by adding a line. No code change is needed.
- Saves store the `id`. Never rename or reuse one.
- `species.json`: `mixesWith` lists the species a second bloodline may come from. It must be listed on both sides.
- `bloodlines.json`: `race` is the editor ID of the playable race the bloodline uses.

## Races from other mods

Every playable race in the load order that is not one of the ten vanilla races is added automatically as a bloodline. By default it is its own species and does not mix. Vampire forms of a race are skipped. What was added is listed in `BloodBirthBanner.log`.

To change that for a race, put a JSON file with any name in `SKSE/Plugins/BloodBirthBanner/compat`. Every field except `race` is optional:

    [
      { "race": "SomeElves.esp|TallElfRace", "species": "mer", "name": "Highborn" },
      { "race": "SomeDemons.esp|DemonRace", "mixesWith": ["human", "mer"] },
      { "race": "SomeMod.esp|DebugRace", "hide": true }
    ]

- `race`: the plugin that adds the race and its editor ID. The log shows both.
- `species`: joins an existing species and follows its mixing rules.
- `mixesWith`: for a race that stays its own species. Applied in both directions.

Saves store the plugin name and editor ID, so load order changes are safe.

## Rules

- The player makes their character in RaceMenu first. 3B opens afterwards and reads the race they made.
- One bloodline counts 100%. Two count 50% each. The first must match that race. The second can be any bloodline that may mix with it.
- Picking a first bloodline or species that does not match prompts the player to change their character or keep it.
- Birthdates run from the 18th of Last Seed, 4E 166 to the 16th of Last Seed, 4E 176.
- The birthsign follows the birth month, except on the Serpent's 28 days a year. Those days are different every year and the same for every player.
- An identity is confirmed once. Its birthsign is stored with it.
- An identity written by a newer version of the mod is left untouched in the save.

## Tests

    g++ -std=c++23 -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc -isystem lib tests/test_core.cpp -o test_core && ./test_core

## Console commands

Only when `testCommands` is true in `settings.json`. Turn it off for release.

- `BBBShow`: prints the character's identity.
- `BBBTest`: permanently sets a sample identity that fits the character's race. Use a throwaway save.
