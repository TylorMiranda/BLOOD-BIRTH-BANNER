#include "Core/Flow.h"
#include "Core/Identity.h"
#include "Core/ModRaces.h"

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

using namespace BBB::Core;

namespace
{
	int failures = 0;
	int checks = 0;

	void Check(bool a_ok, const char* a_what, int a_line)
	{
		++checks;
		if (!a_ok) {
			++failures;
			std::printf("FAIL line %d: %s\n", a_line, a_what);
		}
	}
#define CHECK(x) Check(static_cast<bool>(x), #x, __LINE__)

	std::ifstream Open(const std::string& a_name)
	{
		std::ifstream file("data/SKSE/Plugins/BloodBirthBanner/" + a_name);
		if (!file) {
			std::printf("cannot open %s\n", a_name.c_str());
			std::exit(2);
		}
		return file;
	}

	Catalog LoadShipped()
	{
		Catalog c;
		auto    a = Open("species.json");
		auto    b = Open("bloodlines.json");
		auto    d = Open("birthplaces.json");
		auto    e = Open("banners.json");
		auto    f = Open("backgrounds.json");
		c.LoadSpecies(a);
		c.LoadBloodlines(b);
		Catalog::LoadOptions(d, c.birthplaces);
		Catalog::LoadOptions(e, c.banners);
		Catalog::LoadOptions(f, c.backgrounds);
		return c;
	}

	Choices Sample()
	{
		return { "human", { "colovian", "nord" }, "bruma", { 170, 3, 9 }, "imperial_legion_veteran", "farmer" };
	}

	// The race a player would have made for these choices.
	std::string RaceFor(const Catalog& a_catalog, const Choices& a_choices)
	{
		const auto* line = a_choices.bloodlines.empty() ? nullptr : Catalog::Find(a_catalog.bloodlines, a_choices.bloodlines.front());
		return line ? line->race : "";
	}

	std::vector<Problem> ValidateOwn(const Catalog& a_catalog, const Choices& a_choices)
	{
		return Validate(a_catalog, a_choices, RaceFor(a_catalog, a_choices));
	}

	Date Next(Date a_date)
	{
		if (++a_date.day > kMonths[a_date.month - 1].days) {
			a_date.day = 1;
			if (++a_date.month > 12) {
				a_date.month = 1;
				++a_date.year;
			}
		}
		return a_date;
	}

	void TestCalendar()
	{
		int total = 0;
		for (const auto& m : kMonths) {
			total += m.days;
		}
		CHECK(total == kDaysPerYear);
		CHECK(DayOfYear({ 201, 1, 1 }) == 0);
		CHECK(DayOfYear({ 201, 12, 31 }) == 364);
		CHECK(!(Date{ 170, 2, 29 }.IsValid()));
		CHECK(!(Date{ 170, 13, 1 }.IsValid()));
		CHECK(!(Date{ 170, 0, 1 }.IsValid()));
		CHECK(!(Date{ 170, 1, 0 }.IsValid()));
		CHECK(ToString(kOpeningDay) == "17th of Last Seed, 4E 201");
		CHECK(ToString(Date{ 170, 1, 1 }) == "1st of Morning Star, 4E 170");
		CHECK(ToString(Date{ 170, 1, 12 }) == "12th of Morning Star, 4E 170");
		CHECK(ToString(Date{ 170, 1, 22 }) == "22nd of Morning Star, 4E 170");

		// The day before each edge turns exactly 35, the day after exactly 25, on the opening day.
		CHECK(AgeOn({ 166, 8, 17 }, kOpeningDay) == 35);
		CHECK(AgeOn(kEarliestBirth, kOpeningDay) == 34);
		CHECK(!IsAllowedBirthdate({ 166, 8, 17 }));
		CHECK(IsAllowedBirthdate(kEarliestBirth));
		CHECK(IsAllowedBirthdate(kLatestBirth));
		CHECK(!IsAllowedBirthdate({ 176, 8, 17 }));
		CHECK(AgeOn(kLatestBirth, kOpeningDay) == 25);
		CHECK(AgeOn({ 176, 8, 18 }, kOpeningDay) == 24);
	}

	void TestBirthsigns()
	{
		std::set<std::vector<int>> years;
		for (int year = 166; year <= 176; ++year) {
			std::vector<int> days;
			for (int day = 0; day < kDaysPerYear; ++day) {
				if (IsSerpentDay(year, day)) {
					days.push_back(day);
				}
			}
			CHECK(days.size() == kSerpentDaysPerYear);
			years.insert(days);
		}
		CHECK(years.size() == 11);

		// Every allowed birthday has a sign, and all thirteen can be reached.
		std::set<Birthsign> seen;
		int                 count = 0;
		int                 serpent = 0;
		for (Date d = kEarliestBirth; d <= kLatestBirth; d = Next(d)) {
			const auto sign = BirthsignFor(d);
			CHECK(sign == Birthsign::kSerpent || static_cast<int>(sign) == d.month);
			seen.insert(sign);
			++count;
			serpent += sign == Birthsign::kSerpent;
		}
		CHECK(seen.size() == 13);
		CHECK(count == 10 * kDaysPerYear - 1);
		std::printf("birthdays: %d allowed, %d under the Serpent\n", count, serpent);

		// Fixed results. If one of these changes, players' birthsigns have changed.
		std::printf("Serpent days 4E 170:");
		int hash = 0;
		for (int day = 0; day < kDaysPerYear; ++day) {
			if (IsSerpentDay(170, day)) {
				std::printf(" %d", day);
				hash = (hash * 31 + day) % 1000003;
			}
		}
		std::printf(" (hash %d)\n", hash);
		CHECK(hash == 170381);
		CHECK(ToString(Birthsign::kWarrior) == "The Warrior");
		CHECK(ToString(Birthsign::kSerpent) == "The Serpent");
	}

	void TestCatalog(const Catalog& a_catalog)
	{
		for (const auto& p : a_catalog.Check()) {
			std::printf("data problem: %s\n", p.c_str());
		}
		CHECK(a_catalog.Check().empty());
		CHECK(a_catalog.species.size() == 5);
		CHECK(a_catalog.bloodlines.size() == 14);
		CHECK(!Catalog::Find(a_catalog.birthplaces, "vivec"));
		CHECK(!Catalog::Find(a_catalog.birthplaces, "aldruhn"));
		std::printf("options: %zu bloodlines, %zu birthplaces, %zu banners, %zu backgrounds\n",
			a_catalog.bloodlines.size(), a_catalog.birthplaces.size(), a_catalog.banners.size(), a_catalog.backgrounds.size());

		const std::set<std::string> races{ "NordRace", "ImperialRace", "BretonRace", "RedguardRace", "HighElfRace",
			"WoodElfRace", "DarkElfRace", "OrcRace", "KhajiitRace", "ArgonianRace" };
		std::set<std::string> used;
		for (const auto& b : a_catalog.bloodlines) {
			CHECK(races.contains(b.race));
			used.insert(b.race);
		}
		CHECK(used == races);

		auto broken = a_catalog;
		broken.banners.push_back(broken.banners.front());
		broken.bloodlines.front().species = "dwemer";
		CHECK(broken.Check().size() == 2);
	}

	void TestRules(const Catalog& a_catalog)
	{
		const auto only = [&](const Choices& a_choices, Problem a_problem) {
			return ValidateOwn(a_catalog, a_choices) == std::vector{ a_problem };
		};
		CHECK(ValidateOwn(a_catalog, Sample()).empty());

		auto c = Sample();
		c.bloodlines = { "nord" };
		CHECK(ValidateOwn(a_catalog, c).empty());
		c.bloodlines = { "nord", "altmer" };
		CHECK(ValidateOwn(a_catalog, c).empty());
		c.bloodlines = {};
		CHECK(only(c, Problem::kBloodlineCount));
		c.bloodlines = { "nord", "breton", "altmer" };
		CHECK(only(c, Problem::kBloodlineCount));
		c.bloodlines = { "nord", "nord" };
		CHECK(only(c, Problem::kDuplicateBloodline));
		c.bloodlines = { "altmer" };
		CHECK(only(c, Problem::kBloodlineNotOfSpecies));
		c.bloodlines = { "nord", "khajiit" };
		CHECK(only(c, Problem::kBloodlinesCannotMix));
		c.bloodlines = { "nord", "falmer" };
		CHECK(only(c, Problem::kUnknownBloodline));

		c = Sample();
		c.birthdate = { 166, 8, 17 };
		CHECK(only(c, Problem::kTooOld));
		c.birthdate = { 176, 8, 17 };
		CHECK(only(c, Problem::kTooYoung));
		c.birthdate = { 170, 2, 30 };
		CHECK(only(c, Problem::kInvalidDate));

		CHECK(ValidateOwn(a_catalog, {}).size() == 6);

		// A Nord who picks Breton blood first is asked about it; Breton as the second blood is fine.
		c = Sample();
		c.bloodlines = { "breton" };
		CHECK(Validate(a_catalog, c, "NordRace") == std::vector{ Problem::kNotThisCharacter });
		CHECK(Validate(a_catalog, c, "BretonRace").empty());
		c.bloodlines = { "nord", "breton" };
		CHECK(Validate(a_catalog, c, "nordrace").empty());
		CHECK(Validate(a_catalog, c, "") == std::vector{ Problem::kNotThisCharacter });

		CHECK(a_catalog.BloodlinesOf("NordRace").size() == 1);
		CHECK(a_catalog.BloodlinesOf("ImperialRace").size() == 2);
		CHECK(a_catalog.BloodlinesOf("BretonRace").size() == 2);
		CHECK(a_catalog.BloodlinesOf("WolfRace").empty());
	}

	void TestStore(const Catalog& a_catalog)
	{
		IdentityStore store;
		CHECK(!store.Save());

		auto bad = Sample();
		bad.banner = "nobody";
		CHECK(store.Confirm(a_catalog, bad, RaceFor(a_catalog, bad)) == std::vector{ Problem::kUnknownBanner });
		CHECK(!store.Get());

		CHECK(store.Confirm(a_catalog, Sample(), RaceFor(a_catalog, Sample())).empty());
		CHECK(store.Get()->choices == Sample());
		CHECK(store.Get()->BloodlineShare("nord") == 50);
		CHECK(store.Get()->BloodlineShare("colovian") == 50);
		CHECK(store.Get()->BloodlineShare("altmer") == 0);

		// Locked: a second set of choices is refused and changes nothing.
		auto other = Sample();
		other.bloodlines = { "breton" };
		CHECK(store.Confirm(a_catalog, other, RaceFor(a_catalog, other)) == std::vector{ Problem::kAlreadyConfirmed });
		CHECK(store.Get()->choices == Sample());

		const auto    saved = *store.Save();
		IdentityStore loaded;
		CHECK(loaded.Load(saved));
		CHECK(loaded.Get() == store.Get());

		// The stored birthsign wins over a recalculated one.
		auto altered = *store.Get();
		altered.birthsign = Birthsign::kSerpent;
		CHECK(loaded.Load({ kFormatVersion, Encode(altered) }));
		CHECK(loaded.Get()->birthsign == Birthsign::kSerpent);

		// Every truncation, and trailing bytes, are refused without reading out of bounds.
		for (std::size_t n = 0; n < saved.data.size(); ++n) {
			CHECK(!Decode(kFormatVersion, std::span(saved.data).first(n)));
		}
		auto longer = saved.data;
		longer.push_back(0);
		CHECK(!Decode(kFormatVersion, longer));

		// A save from a newer version is kept intact and cannot be overwritten.
		IdentityStore newer;
		CHECK(!newer.Load({ 99, { 1, 2, 3 } }));
		CHECK(newer.IsUnreadable());
		CHECK(newer.Confirm(a_catalog, Sample(), RaceFor(a_catalog, Sample())) == std::vector{ Problem::kSaveUnreadable });
		CHECK(newer.Save()->version == 99);
		CHECK((newer.Save()->data == std::vector<std::uint8_t>{ 1, 2, 3 }));

		newer.Reset();
		CHECK(newer.Confirm(a_catalog, other, RaceFor(a_catalog, other)).empty());
		CHECK(newer.Get()->BloodlineShare("breton") == 100);
	}

	void TestModRaces(const Catalog& a_catalog)
	{
		const std::vector<ModRace> races{
			{ "Skyrim.esm", "NordRace", "Nord" },            // built in
			{ "Overhaul.esp", "highelfrace", "High Elf" },   // same race, other case
			{ "Lizards.esp", "SaurianRace", "Saurian" },
			{ "Lizards.esp", "SaurianRaceVampire", "Saurian" },
			{ "Vampires.esp", "BornVampire", "Born Vampire" },  // no base race, so it stays
			{ "A.esp", "FoxRace", "Fox" },
			{ "B.esp", "FoxRace", "Fox" },
			{ "Elves.esp", "TallElfRace", "Tall Elf" },
			{ "Demons.esp", "DemonRace", "Demon" },
			{ "Test.esp", "DebugRace", "Debug" },
			{ "Test.esp", "NamelessRace", "" },
		};
		std::istringstream    file(R"([
			{ "race": "elves.esp|tallelfrace", "species": "mer", "name": "Highborn" },
			{ "race": "Demons.esp|DemonRace", "mixesWith": ["human", "nobody"] },
			{ "race": "Lizards.esp|SaurianRace", "species": "typo" },
			{ "race": "Test.esp|DebugRace", "hide": true }
		])");
		std::vector<RaceRule> rules;
		LoadRaceRules(file, rules);

		auto c = a_catalog;
		AddModRaces(c, races, rules);
		CHECK(c.Check().empty());
		CHECK(c.bloodlines.size() == a_catalog.bloodlines.size() + 7);
		CHECK(c.species.size() == a_catalog.species.size() + 6);
		CHECK(!Catalog::Find(c.bloodlines, "Test.esp|DebugRace"));
		CHECK(!Catalog::Find(c.bloodlines, "Lizards.esp|SaurianRaceVampire"));
		CHECK(Catalog::Find(c.bloodlines, "Vampires.esp|BornVampire"));
		CHECK(Catalog::Find(c.bloodlines, "Lizards.esp|SaurianRace")->species == "Lizards.esp|SaurianRace");
		CHECK(Catalog::Find(c.bloodlines, "Elves.esp|TallElfRace")->species == "mer");
		CHECK(Catalog::Find(c.bloodlines, "Elves.esp|TallElfRace")->name == "Highborn");
		CHECK(Catalog::Find(c.bloodlines, "A.esp|FoxRace")->name != Catalog::Find(c.bloodlines, "B.esp|FoxRace")->name);
		CHECK(Catalog::Find(c.bloodlines, "Test.esp|NamelessRace")->name == "NamelessRace");

		// The result does not depend on load order.
		auto reversed = races;
		std::ranges::reverse(reversed);
		auto d = a_catalog;
		AddModRaces(d, reversed, rules);
		CHECK(std::ranges::equal(c.bloodlines, d.bloodlines, {}, &Bloodline::name, &Bloodline::name));

		const auto with = [](std::string a_species, std::vector<std::string> a_lines) {
			auto s = Sample();
			s.species = std::move(a_species);
			s.bloodlines = std::move(a_lines);
			return s;
		};
		CHECK(ValidateOwn(c, with("Lizards.esp|SaurianRace", { "Lizards.esp|SaurianRace" })).empty());
		CHECK(ValidateOwn(c, with("human", { "nord", "Lizards.esp|SaurianRace" })) == std::vector{ Problem::kBloodlinesCannotMix });
		CHECK(ValidateOwn(c, with("human", { "nord", "Demons.esp|DemonRace" })).empty());
		CHECK(ValidateOwn(c, with("Demons.esp|DemonRace", { "Demons.esp|DemonRace", "nord" })).empty());
		CHECK(ValidateOwn(c, with("mer", { "Elves.esp|TallElfRace", "nord" })).empty());

		// A character of a modded race survives saving, and loading after the mod is removed.
		IdentityStore store;
		CHECK(store.Confirm(c, with("Lizards.esp|SaurianRace", { "Lizards.esp|SaurianRace" }), "SaurianRace").empty());
		IdentityStore loaded;
		CHECK(loaded.Load(*store.Save()));
		CHECK(loaded.Get() == store.Get());

		auto none = a_catalog;
		CHECK(AddModRaces(none, {}, rules).empty());
		CHECK(none.bloodlines.size() == a_catalog.bloodlines.size());
	}

	void TestFlow(const Catalog& a_catalog)
	{
		using R = Flow::Result;

		// A Nord: species and blood are known, nothing else is.
		Flow f(a_catalog, "NordRace", "Nord");
		CHECK(f.IsUsable());
		CHECK(f.PickedSpecies()->id == "human");
		CHECK(f.PickedFirst()->id == "nord");
		CHECK(f.Rows().size() == 5);
		CHECK(f.Accept() == R::kChanged);
		CHECK(f.CurrentStep() == Step::kFirstBlood);

		// Breton blood asks first, and staying puts the highlight back.
		for (int i = 0; i < 3; ++i) {
			f.Vertical(1);
		}
		CHECK(f.PickedFirst()->id == "breton");
		f.Accept();
		CHECK(f.Asking() == "Breton");
		CHECK(f.AskingButton() == 1);
		CHECK(f.Accept() == R::kChanged);
		CHECK(f.Asking().empty() && f.PickedFirst()->id == "nord" && f.CurrentStep() == Step::kFirstBlood);

		// Changing the character reopens creation; coming back as a Breton starts over with that race.
		for (int i = 0; i < 3; ++i) {
			f.Vertical(1);
		}
		f.Accept();
		f.Horizontal(1);
		CHECK(f.Accept() == R::kChangeCharacter);
		f.SetRace("BretonRace", "Breton");
		CHECK(f.CurrentStep() == Step::kSpecies);
		CHECK(!f.PickedFirst());  // Breton and Reachman both fit
		f.SetRace("NordRace", "Nord");

		// Another species asks too.
		f.Vertical(1);
		f.Accept();
		CHECK(f.Asking() == "Mer");
		f.Back();
		CHECK(f.PickedSpecies()->id == "human" && f.PickedFirst()->id == "nord");

		// Enter does nothing until something is highlighted, on every later screen.
		f.Accept();
		f.Accept();
		CHECK(f.CurrentStep() == Step::kSecondBlood);
		CHECK(f.Accept() == R::kNothing);
		f.Vertical(1);
		CHECK(!f.PickedSecond());
		f.Vertical(1);
		CHECK(f.PickedSecond()->id == "colovian");
		f.Accept();
		CHECK(f.CurrentStep() == Step::kBirthplace);
		CHECK(f.Accept() == R::kNothing);
		CHECK(f.Heading() == "Skyrim, 1 of 10");
		f.Horizontal(1);
		CHECK(f.Heading() == "Cyrodiil, 2 of 10");
		f.Vertical(1);
		f.Vertical(1);
		CHECK(f.PickedOption(Step::kBirthplace)->id == "bruma");
		f.Accept();
		CHECK(f.Accept() == R::kNothing);
		f.Horizontal(1);
		f.Accept();
		CHECK(f.CurrentStep() == Step::kBanner);
		CHECK(f.Accept() == R::kNothing);
		f.Vertical(1);
		f.Accept();
		CHECK(f.Accept() == R::kNothing);
		f.Horizontal(-1);
		CHECK(f.Heading().ends_with("15 of 15"));
		f.Vertical(-1);
		f.Accept();
		CHECK(f.CurrentStep() == Step::kReview && f.Position() == 6);
		CHECK(f.Accept() == R::kConfirm);
		CHECK(Validate(a_catalog, f.GetChoices(), "NordRace").empty());
		CHECK((f.GetChoices().bloodlines == std::vector<std::string>{ "nord", "colovian" }));

		// Going back keeps the answers.
		f.Back();
		f.Back();
		CHECK(f.PickedOption(Step::kBanner));
		CHECK(f.PickedOption(Step::kBirthplace)->id == "bruma");

		// Khajiit have no second blood, both ways.
		Flow k(a_catalog, "KhajiitRace", "Khajiit");
		k.Accept();
		k.Accept();
		CHECK(k.CurrentStep() == Step::kBirthplace);
		k.Back();
		CHECK(k.CurrentStep() == Step::kFirstBlood);
		k.Back();
		CHECK(k.Back() == R::kLater);

		CHECK(!Flow(a_catalog, "WolfRace", "Wolf").IsUsable());

		// No way of moving the date leaves the allowed years.
		Flow d(a_catalog, "KhajiitRace", "Khajiit");
		d.Accept();
		d.Accept();
		d.Vertical(1);
		d.Accept();
		CHECK(d.CurrentStep() == Step::kBirthdate);
		unsigned x = 7;
		for (int i = 0; i < 20000; ++i) {
			x = x * 1103515245u + 12345u;
			if ((x >> 16) % 4 == 0) {
				d.Vertical(1);
			}
			d.Horizontal((x >> 20) % 2 ? 1 : -1);
			if (!IsAllowedBirthdate(d.Birthdate())) {
				CHECK(false);
				break;
			}
		}
	}
}

int main()
{
	const auto catalog = LoadShipped();
	TestCalendar();
	TestBirthsigns();
	TestCatalog(catalog);
	TestRules(catalog);
	TestStore(catalog);
	TestModRaces(catalog);
	TestFlow(catalog);
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
