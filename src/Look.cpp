#include "Look.h"

#include <nlohmann/json.hpp>

namespace BBB::Look
{
	namespace
	{
		constexpr auto kPath = "Data/SKSE/Plugins/BloodBirthBanner/look.json";

		std::unordered_map<std::string, Shape>         shapes;
		std::unordered_map<std::string, std::uint32_t> cloths;
		std::unordered_map<std::string, std::string>   texts;
	}

	void Load()
	{
		std::ifstream file{ kPath };
		if (!file) {
			REX::ERROR("{} is missing. The menu will have no pictures.", kPath);
			return;
		}
		try {
			const auto json = nlohmann::json::parse(file);
			for (const auto& [name, colour] : json.at("cloth").items()) {
				cloths[name] = static_cast<std::uint32_t>(std::stoul(colour.get<std::string>(), nullptr, 16));
			}
			for (const auto& [name, text] : json.at("text").items()) {
				texts[name] = text.get<std::string>();
			}
			for (const auto& [name, entry] : json.at("shapes").items()) {
				Shape shape;
				shape.box = entry.at("box").get<std::array<double, 3>>();
				if (entry.contains("fill")) {
					shape.fill = entry.at("fill").get<std::vector<std::vector<double>>>();
				}
				if (entry.contains("line")) {
					shape.line = entry.at("line").get<std::vector<std::vector<double>>>();
					shape.width = entry.at("width").get<double>();
				}
				shapes[name] = std::move(shape);
			}
		} catch (const std::exception& e) {
			REX::ERROR("{} could not be read: {}", kPath, e.what());
		}
	}

	const Shape* FindShape(const std::string& a_name)
	{
		const auto it = shapes.find(a_name);
		return it != shapes.end() ? std::addressof(it->second) : nullptr;
	}

	std::uint32_t Cloth(const std::string& a_bloodline)
	{
		auto it = cloths.find(a_bloodline);
		if (it == cloths.end()) {
			it = cloths.find("other");
		}
		return it != cloths.end() ? it->second : 0x50585D;
	}

	std::string Text(const std::string& a_name)
	{
		const auto it = texts.find(a_name);
		return it != texts.end() ? it->second : std::string{};
	}

	std::string Slug(std::string_view a_name)
	{
		std::string result;
		for (const auto c : a_name) {
			if (c == '\'') {
				continue;
			}
			const auto lower = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) {
				result += lower;
			} else if (!result.empty() && result.back() != '_') {
				result += '_';
			}
		}
		while (!result.empty() && result.back() == '_') {
			result.pop_back();
		}
		return result;
	}
}
