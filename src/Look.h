#pragma once

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

// How the options look: placeholder shapes, cloth colours and descriptions, from look.json.
// Artwork in Interface/BloodBirthBanner/art replaces a shape of the same name.
namespace BBB::Look
{
	struct Shape
	{
		std::array<double, 3>            box{};  // left, top, size of the square it is drawn in
		std::vector<std::vector<double>> fill;   // closed outlines: x, y, x, y
		std::vector<std::vector<double>> line;
		double                           width{ 1 };
	};

	void Load();

	[[nodiscard]] const Shape*  FindShape(const std::string& a_name);
	[[nodiscard]] std::uint32_t Cloth(const std::string& a_bloodline);
	[[nodiscard]] std::string   Text(const std::string& a_name);

	// "Imperial City" becomes "imperial_city", the way art files are named.
	[[nodiscard]] std::string Slug(std::string_view a_name);
}
