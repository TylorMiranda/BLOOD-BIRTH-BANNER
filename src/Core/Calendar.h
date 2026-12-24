#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <string>
#include <string_view>

// Tamrielic calendar, Fourth Era. 365 days, no leap years.
namespace BBB::Core
{
	struct Month
	{
		std::string_view name;
		std::uint8_t     days;
	};

	inline constexpr std::array<Month, 12> kMonths{ {
		{ "Morning Star", 31 },
		{ "Sun's Dawn", 28 },
		{ "First Seed", 31 },
		{ "Rain's Hand", 30 },
		{ "Second Seed", 31 },
		{ "Mid Year", 30 },
		{ "Sun's Height", 31 },
		{ "Last Seed", 31 },
		{ "Hearthfire", 30 },
		{ "Frostfall", 31 },
		{ "Sun's Dusk", 30 },
		{ "Evening Star", 31 },
	} };

	inline constexpr int kDaysPerYear = 365;

	struct Date
	{
		std::uint16_t year{ 0 };   // Fourth Era
		std::uint8_t  month{ 0 };  // 1 to 12
		std::uint8_t  day{ 0 };    // 1 to 31

		constexpr auto operator<=>(const Date&) const = default;

		[[nodiscard]] constexpr bool IsValid() const
		{
			return month >= 1 && month <= 12 && day >= 1 && day <= kMonths[month - 1].days;
		}
	};

	// The day the game opens.
	inline constexpr Date kOpeningDay{ 201, 8, 17 };

	// Older than 25 and younger than 35 on the opening day, so both birthdays themselves are excluded.
	inline constexpr Date kEarliestBirth{ 166, 8, 18 };
	inline constexpr Date kLatestBirth{ 176, 8, 16 };

	// 0 for the 1st of Morning Star. The date must be valid.
	[[nodiscard]] constexpr int DayOfYear(const Date& a_date)
	{
		int result = a_date.day - 1;
		for (int i = 0; i < a_date.month - 1; ++i) {
			result += kMonths[i].days;
		}
		return result;
	}

	// Completed years between birth and a_on.
	[[nodiscard]] constexpr int AgeOn(const Date& a_birth, const Date& a_on)
	{
		const bool hadBirthday = a_on.month > a_birth.month || (a_on.month == a_birth.month && a_on.day >= a_birth.day);
		return a_on.year - a_birth.year - (hadBirthday ? 0 : 1);
	}

	[[nodiscard]] constexpr bool IsAllowedBirthdate(const Date& a_date)
	{
		return a_date.IsValid() && a_date >= kEarliestBirth && a_date <= kLatestBirth;
	}

	[[nodiscard]] inline std::string ToString(const Date& a_date)
	{
		if (!a_date.IsValid()) {
			return "invalid date";
		}
		const int  d = a_date.day;
		const bool teen = d >= 11 && d <= 13;
		const auto suffix = teen ? "th" : d % 10 == 1 ? "st" :
		                              d % 10 == 2     ? "nd" :
		                              d % 10 == 3     ? "rd" :
		                                                "th";
		return std::to_string(d) + suffix + " of " + std::string(kMonths[a_date.month - 1].name) + ", 4E " + std::to_string(a_date.year);
	}
}
