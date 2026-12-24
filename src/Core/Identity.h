#pragma once

#include "Core/Birthsign.h"
#include "Core/Catalog.h"

#include <cstring>
#include <optional>
#include <span>

namespace BBB::Core
{
	// The six choices.
	struct Choices
	{
		std::string              species;
		std::vector<std::string> bloodlines;  // one, or two; the first must match the race the player made
		std::string              birthplace;
		Date                     birthdate;
		std::string              banner;
		std::string              background;

		bool operator==(const Choices&) const = default;
	};

	// Why a set of choices was refused.
	enum class Problem
	{
		kAlreadyConfirmed,
		kSaveUnreadable,
		kUnknownSpecies,
		kBloodlineCount,
		kUnknownBloodline,
		kDuplicateBloodline,
		kBloodlineNotOfSpecies,
		kBloodlinesCannotMix,
		kNotThisCharacter,  // the first bloodline is not the race the player made
		kUnknownBirthplace,
		kInvalidDate,
		kTooOld,
		kTooYoung,
		kUnknownBanner,
		kUnknownBackground
	};

	[[nodiscard]] constexpr std::string_view ToString(Problem a_problem)
	{
		switch (a_problem) {
		case Problem::kAlreadyConfirmed:
			return "this character's identity is already set";
		case Problem::kSaveUnreadable:
			return "this save holds an identity this version cannot read";
		case Problem::kUnknownSpecies:
			return "unknown species";
		case Problem::kBloodlineCount:
			return "choose one or two bloodlines";
		case Problem::kUnknownBloodline:
			return "unknown bloodline";
		case Problem::kDuplicateBloodline:
			return "the two bloodlines are the same";
		case Problem::kBloodlineNotOfSpecies:
			return "the first bloodline does not belong to the chosen species";
		case Problem::kBloodlinesCannotMix:
			return "these bloodlines cannot mix";
		case Problem::kNotThisCharacter:
			return "the first bloodline does not match this character's race";
		case Problem::kUnknownBirthplace:
			return "unknown birthplace";
		case Problem::kInvalidDate:
			return "that date does not exist";
		case Problem::kTooOld:
			return "must be younger than 35 on the 17th of Last Seed, 4E 201";
		case Problem::kTooYoung:
			return "must be older than 25 on the 17th of Last Seed, 4E 201";
		case Problem::kUnknownBanner:
			return "unknown banner";
		case Problem::kUnknownBackground:
			return "unknown background";
		}
		return "unknown problem";
	}

	// Every reason the choices are not allowed. Empty means they are fine.
	// a_race is the editor ID of the race the player made in character creation.
	[[nodiscard]] inline std::vector<Problem> Validate(const Catalog& a_catalog, const Choices& a_choices, std::string_view a_race)
	{
		std::vector<Problem> problems;

		const auto* species = Catalog::Find(a_catalog.species, a_choices.species);
		if (!species) {
			problems.push_back(Problem::kUnknownSpecies);
		}

		const auto& lines = a_choices.bloodlines;
		if (lines.empty() || lines.size() > 2) {
			problems.push_back(Problem::kBloodlineCount);
		} else {
			const auto* first = Catalog::Find(a_catalog.bloodlines, lines[0]);
			const auto* second = lines.size() == 2 ? Catalog::Find(a_catalog.bloodlines, lines[1]) : nullptr;
			if (!first || (lines.size() == 2 && !second)) {
				problems.push_back(Problem::kUnknownBloodline);
			} else {
				if (first == second) {
					problems.push_back(Problem::kDuplicateBloodline);
				}
				if (species && first->species != species->id) {
					problems.push_back(Problem::kBloodlineNotOfSpecies);
				}
				if (!SameEditorID(first->race, a_race)) {
					problems.push_back(Problem::kNotThisCharacter);
				}
				if (second) {
					const auto* own = Catalog::Find(a_catalog.species, first->species);
					if (!own || std::ranges::find(own->mixesWith, second->species) == own->mixesWith.end()) {
						problems.push_back(Problem::kBloodlinesCannotMix);
					}
				}
			}
		}

		if (!Catalog::Find(a_catalog.birthplaces, a_choices.birthplace)) {
			problems.push_back(Problem::kUnknownBirthplace);
		}
		if (!a_choices.birthdate.IsValid()) {
			problems.push_back(Problem::kInvalidDate);
		} else if (a_choices.birthdate < kEarliestBirth) {
			problems.push_back(Problem::kTooOld);
		} else if (a_choices.birthdate > kLatestBirth) {
			problems.push_back(Problem::kTooYoung);
		}
		if (!Catalog::Find(a_catalog.banners, a_choices.banner)) {
			problems.push_back(Problem::kUnknownBanner);
		}
		if (!Catalog::Find(a_catalog.backgrounds, a_choices.background)) {
			problems.push_back(Problem::kUnknownBackground);
		}
		return problems;
	}

	// A confirmed set of choices. The birthsign is stored, so a later change to the
	// Serpent's days can never change an existing character.
	struct Identity
	{
		Choices   choices;
		Birthsign birthsign{};

		bool operator==(const Identity&) const = default;

		// Percent of a bloodline's effects this character gets: 100, 50 or 0.
		[[nodiscard]] int BloodlineShare(std::string_view a_id) const
		{
			const auto& lines = choices.bloodlines;
			return std::ranges::find(lines, a_id) == lines.end() ? 0 : lines.size() == 1 ? 100 : 50;
		}
	};

	// Save format. Little-endian, strings are a u16 length and bytes. Raise the version on any change
	// and keep reading the old ones.
	inline constexpr std::uint32_t kFormatVersion = 1;

	[[nodiscard]] inline std::vector<std::uint8_t> Encode(const Identity& a_identity)
	{
		std::vector<std::uint8_t> out;
		const auto                u16 = [&](std::size_t a_value) {
			out.push_back(static_cast<std::uint8_t>(a_value & 0xFF));
			out.push_back(static_cast<std::uint8_t>((a_value >> 8) & 0xFF));
		};
		const auto text = [&](const std::string& a_value) {
			u16(a_value.size());
			out.insert(out.end(), a_value.begin(), a_value.end());
		};

		const auto& c = a_identity.choices;
		text(c.species);
		out.push_back(static_cast<std::uint8_t>(c.bloodlines.size()));
		for (const auto& line : c.bloodlines) {
			text(line);
		}
		text(c.birthplace);
		u16(c.birthdate.year);
		out.push_back(c.birthdate.month);
		out.push_back(c.birthdate.day);
		text(c.banner);
		text(c.background);
		out.push_back(static_cast<std::uint8_t>(a_identity.birthsign));
		return out;
	}

	// Checks structure only. Ids are not checked against the catalog, so removing an option
	// from the data never destroys a character that already has it.
	[[nodiscard]] inline std::optional<Identity> Decode(std::uint32_t a_version, std::span<const std::uint8_t> a_data)
	{
		if (a_version != kFormatVersion) {
			return std::nullopt;
		}

		std::size_t pos = 0;
		bool        ok = true;
		const auto  u8 = [&]() -> std::uint8_t {
			if (pos >= a_data.size()) {
				ok = false;
				return 0;
			}
			return a_data[pos++];
		};
		const auto u16 = [&]() -> std::uint16_t {
			const auto low = u8();
			const auto high = u8();
			return static_cast<std::uint16_t>(low | (high << 8));
		};
		const auto text = [&]() -> std::string {
			const std::size_t size = u16();
			if (!ok || size == 0 || size > a_data.size() - pos) {
				ok = false;
				return {};
			}
			std::string result(a_data.begin() + static_cast<std::ptrdiff_t>(pos), a_data.begin() + static_cast<std::ptrdiff_t>(pos + size));
			pos += size;
			return result;
		};

		Identity result;
		auto&    c = result.choices;
		c.species = text();
		const auto count = u8();
		if (count < 1 || count > 2) {
			return std::nullopt;
		}
		for (int i = 0; i < count; ++i) {
			c.bloodlines.push_back(text());
		}
		c.birthplace = text();
		c.birthdate.year = u16();
		c.birthdate.month = u8();
		c.birthdate.day = u8();
		c.banner = text();
		c.background = text();
		const auto sign = u8();
		if (!ok || pos != a_data.size() || !c.birthdate.IsValid() || sign < 1 || sign > kBirthsignNames.size()) {
			return std::nullopt;
		}
		result.birthsign = static_cast<Birthsign>(sign);
		return result;
	}

	// One character's identity. Confirm works once; after that only a new game or a load changes it.
	class IdentityStore
	{
	public:
		struct Record
		{
			std::uint32_t             version{ 0 };
			std::vector<std::uint8_t> data;
		};

		std::vector<Problem> Confirm(const Catalog& a_catalog, const Choices& a_choices, std::string_view a_race)
		{
			if (_identity) {
				return { Problem::kAlreadyConfirmed };
			}
			if (_unreadable) {
				return { Problem::kSaveUnreadable };
			}
			auto problems = Validate(a_catalog, a_choices, a_race);
			if (problems.empty()) {
				_identity = Identity{ a_choices, BirthsignFor(a_choices.birthdate) };
			}
			return problems;
		}

		[[nodiscard]] const std::optional<Identity>& Get() const { return _identity; }
		[[nodiscard]] bool                           IsUnreadable() const { return _unreadable.has_value(); }

		void Reset()
		{
			_identity.reset();
			_unreadable.reset();
		}

		// What to write to the save, if anything.
		[[nodiscard]] std::optional<Record> Save() const
		{
			if (_identity) {
				return Record{ kFormatVersion, Encode(*_identity) };
			}
			return _unreadable;
		}

		// Returns false if the record could not be read. It is then kept as is and written back on save.
		bool Load(Record a_record)
		{
			Reset();
			_identity = Decode(a_record.version, a_record.data);
			if (!_identity) {
				_unreadable = std::move(a_record);
			}
			return _identity.has_value();
		}

	private:
		std::optional<Identity> _identity;
		std::optional<Record>   _unreadable;
	};
}
