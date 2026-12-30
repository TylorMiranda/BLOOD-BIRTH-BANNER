#include "Commands.h"

#include "Data.h"
#include "Menu.h"
#include "Storage.h"

namespace BBB::Commands
{
	namespace
	{
		// Debug-only engine commands that do nothing in the released game. A free one is renamed for each of ours.
		constexpr std::array kDonors{ "ShowRenderPasses"sv, "DumpTexturePalette"sv, "ToggleMemStats"sv, "TestCode"sv, "TestSeenData"sv, "ToggleHeapTracking"sv };

		void Say(const std::string& a_text)
		{
			if (auto* console = RE::ConsoleLog::GetSingleton()) {
				console->Print("%s", a_text.c_str());
			}
			REX::INFO("{}", a_text);
		}

		// The display name, or the bare id if the option was removed from the data.
		template <class T>
		std::string Name(const std::vector<T>& a_list, const std::string& a_id)
		{
			const auto* found = Core::Catalog::Find(a_list, a_id);
			return found ? found->name : a_id;
		}

		bool Show(const RE::SCRIPT_PARAMETER*, RE::SCRIPT_FUNCTION::ScriptData*, RE::TESObjectREFR*, RE::TESObjectREFR*, RE::Script*, RE::ScriptLocals*, double&, std::uint32_t&)
		{
			const auto identity = Storage::Get();
			if (!identity) {
				Say(Storage::IsUnreadable() ? "3B: this save holds an identity this version cannot read." : "3B: no identity set.");
				return true;
			}

			const auto& data = Data::Options();
			const auto& c = identity->choices;
			std::string lines;
			for (const auto& line : c.bloodlines) {
				lines += (lines.empty() ? "" : ", ") + Name(data.bloodlines, line) + " " + std::to_string(identity->BloodlineShare(line)) + "%";
			}
			Say("3B: Species: " + Name(data.species, c.species));
			Say("3B: Bloodline: " + lines);
			Say("3B: Birthplace: " + Name(data.birthplaces, c.birthplace));
			Say("3B: Born: " + Core::ToString(c.birthdate) + ", under " + std::string(Core::ToString(identity->birthsign)));
			Say("3B: Banner: " + Name(data.banners, c.banner));
			Say("3B: Background: " + Name(data.backgrounds, c.background));
			return true;
		}

		bool Test(const RE::SCRIPT_PARAMETER*, RE::SCRIPT_FUNCTION::ScriptData*, RE::TESObjectREFR*, RE::TESObjectREFR*, RE::Script*, RE::ScriptLocals*, double&, std::uint32_t&)
		{
			if (!Data::IsUsable()) {
				Say("3B: the option files are missing or broken. See BloodBirthBanner.log.");
				return true;
			}

			// The sample follows the character the player made, mixed where that is allowed.
			const auto& data = Data::Options();
			const auto  race = Storage::PlayerRace();
			const auto  own = data.BloodlinesOf(race);
			if (own.empty()) {
				Say("3B: no bloodline uses this character's race (" + race + ").");
				return true;
			}
			Core::Choices choices{ own.front()->species, { own.front()->id }, "bruma", { 170, 3, 9 }, "imperial_legion_veteran", "farmer" };
			for (const auto& other : data.bloodlines) {
				auto mixed = choices;
				mixed.bloodlines.push_back(other.id);
				if (!Core::SameEditorID(other.race, race) && Core::Validate(data, mixed, race).empty()) {
					choices = std::move(mixed);
					break;
				}
			}
			const auto problems = Storage::Confirm(choices);
			if (problems.empty()) {
				Say("3B: sample identity set. Save, reload, then run BBBShow.");
			}
			for (const auto problem : problems) {
				Say("3B: refused, " + std::string(Core::ToString(problem)) + ".");
			}
			return true;
		}

		bool OpenMenu(const RE::SCRIPT_PARAMETER*, RE::SCRIPT_FUNCTION::ScriptData*, RE::TESObjectREFR*, RE::TESObjectREFR*, RE::Script*, RE::ScriptLocals*, double&, std::uint32_t&)
		{
			if (Storage::Get()) {
				Say("3B: this character's identity is already set.");
			} else {
				Say(Menu::Open() ? "3B: close the console to see the menu." : "3B: the menu could not open. See BloodBirthBanner.log.");
			}
			return true;
		}
	}

	void Register()
	{
		struct Command
		{
			const char*                     name;
			const char*                     help;
			RE::SCRIPT_FUNCTION::Execute_t* run;
		};
		constexpr std::array commands{
			Command{ "BBBShow", "Shows this character's Blood, Birth, & Banner identity", &Show },
			Command{ "BBBTest", "Permanently sets a sample identity on this character", &Test },
			Command{ "BBBMenu", "Opens the Blood, Birth, & Banner menu", &OpenMenu },
		};

		std::size_t next = 0;
		for (const auto donor : kDonors) {
			if (next == commands.size()) {
				break;
			}
			auto* slot = RE::SCRIPT_FUNCTION::LocateConsoleCommand(donor);
			if (!slot) {
				continue;
			}
			const auto& command = commands[next++];
			slot->functionName = command.name;
			slot->shortName = "";
			slot->helpString = command.help;
			slot->referenceFunction = false;
			slot->SetParameters();
			slot->executeFunction = command.run;
			slot->conditionFunction = nullptr;
			slot->editorFilter = false;
			slot->invalidatesCellList = false;
			REX::INFO("Console command {} registered", command.name);
		}
		if (next < commands.size()) {
			REX::ERROR("No free console command slot for {}", commands[next].name);
		}
	}
}
