#pragma once

#include "Core/Calendar.h"

namespace BBB::Core
{
	// Values are written to saves. Never renumber them.
	enum class Birthsign : std::uint8_t
	{
		kRitual = 1,
		kLover,
		kLord,
		kMage,
		kShadow,
		kSteed,
		kApprentice,
		kWarrior,
		kLady,
		kTower,
		kAtronach,
		kThief,
		kSerpent
	};

	inline constexpr std::array<std::string_view, 13> kBirthsignNames{
		"The Ritual", "The Lover", "The Lord", "The Mage", "The Shadow", "The Steed", "The Apprentice",
		"The Warrior", "The Lady", "The Tower", "The Atronach", "The Thief", "The Serpent"
	};

	[[nodiscard]] constexpr std::string_view ToString(Birthsign a_sign)
	{
		const auto index = static_cast<std::size_t>(a_sign) - 1;
		return index < kBirthsignNames.size() ? kBirthsignNames[index] : std::string_view{ "unknown" };
	}

	// The Serpent has no month. It wanders: 28 scattered days a year, different every year,
	// the same for every player. The year is cut into 28 spans of 13 or 14 days and the
	// Serpent takes one day in each.
	inline constexpr int kSerpentDaysPerYear = 28;

	namespace detail
	{
		// SplitMix64. Written out so the result never depends on a standard library.
		[[nodiscard]] constexpr std::uint64_t Mix(std::uint64_t a_value)
		{
			a_value += 0x9E3779B97F4A7C15ull;
			a_value = (a_value ^ (a_value >> 30)) * 0xBF58476D1CE4E5B9ull;
			a_value = (a_value ^ (a_value >> 27)) * 0x94D049BB133111EBull;
			return a_value ^ (a_value >> 31);
		}
	}

	[[nodiscard]] constexpr bool IsSerpentDay(int a_year, int a_dayOfYear)
	{
		for (int span = 0; span < kSerpentDaysPerYear; ++span) {
			const int first = span * kDaysPerYear / kSerpentDaysPerYear;
			const int end = (span + 1) * kDaysPerYear / kSerpentDaysPerYear;
			if (a_dayOfYear >= first && a_dayOfYear < end) {
				const auto roll = detail::Mix(static_cast<std::uint64_t>(a_year) * 64 + static_cast<std::uint64_t>(span));
				return a_dayOfYear == first + static_cast<int>(roll % static_cast<std::uint64_t>(end - first));
			}
		}
		return false;
	}

	// The date must be valid.
	[[nodiscard]] constexpr Birthsign BirthsignFor(const Date& a_date)
	{
		return IsSerpentDay(a_date.year, DayOfYear(a_date)) ? Birthsign::kSerpent : static_cast<Birthsign>(a_date.month);
	}
}
