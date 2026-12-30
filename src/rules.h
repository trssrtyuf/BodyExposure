// Which lines fit what can be seen. Needs no game.
#pragma once

#include <nlohmann/json.hpp>

#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace rules
{
	struct Rule
	{
		std::string                name, who = "any";
		std::map<std::string, int> when;  // zone or group -> at least this percent bare
		std::vector<std::string>   lines;
	};

	struct Book
	{
		std::vector<Rule> rules;
		int               pause = 30;      // seconds between any two comments
		float             distance = 450;  // game units
		bool              showText = true;  // the corner notification, besides the voice

		std::string Load(const std::string& a_path)
		{
			rules.clear();
			std::ifstream file(a_path);
			if (!file) {
				return "cannot open " + a_path;
			}
			try {
				const auto json = nlohmann::json::parse(file);
				pause = json.value("pause_seconds", 30);
				distance = json.value("distance", 450.0f);
				showText = json.value("show_text", true);
				for (const auto& r : json.at("rules")) {
					rules.push_back({ r.at("name").get<std::string>(), r.value("who", std::string("any")),
						r.at("when").get<std::map<std::string, int>>(), r.at("lines").get<std::vector<std::string>>() });
				}
			} catch (const std::exception& e) {
				rules.clear();
				return std::string("damaged comments.json: ") + e.what();
			}
			return "";
		}

		// the first rule that fits wins, so the file is ordered from most to least striking
		template <class Who>
		const Rule* Find(const std::map<std::string, int>& a_values, Who a_is) const
		{
			for (const auto& rule : rules) {
				bool fits = !rule.lines.empty() && !rule.when.empty() && a_is(rule.who);
				for (const auto& [name, least] : rule.when) {
					const auto it = a_values.find(name);
					fits = fits && it != a_values.end() && it->second >= least;
				}
				if (fits) {
					return &rule;
				}
			}
			return nullptr;
		}
	};
}
