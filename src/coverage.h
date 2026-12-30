// The part that needs no game: reads the scan results and combines what someone wears.
#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace coverage
{
	// slot bits: 30 is bit 0
	inline constexpr std::uint32_t kBody = 1u << (32 - 30);
	inline constexpr std::uint32_t kHands = 1u << (33 - 30);
	inline constexpr std::uint32_t kFeet = 1u << (37 - 30);

	struct Worn
	{
		std::string              name;
		std::uint32_t            slots = 0;
		std::vector<std::string> models;
	};

	// "Meshes\Armor\Hide\F\CuirassLight_1.nif" -> "armor/hide/f/cuirasslight"
	inline std::string Key(std::string s)
	{
		for (auto& c : s) {
			c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		for (const char* prefix : { "data/", "meshes/" }) {
			if (s.rfind(prefix, 0) == 0) {
				s.erase(0, std::string(prefix).size());
			}
		}
		if (s.size() > 4 && s.compare(s.size() - 4, 4, ".nif") == 0) {
			s.erase(s.size() - 4);
		}
		if (s.size() > 2 && (s.compare(s.size() - 2, 2, "_0") == 0 || s.compare(s.size() - 2, 2, "_1") == 0)) {
			s.erase(s.size() - 2);
		}
		return s;
	}

	// things on the body that are not clothing
	inline bool Ignored(const std::string& a_key)
	{
		return a_key.find("/sos/") != std::string::npos || a_key.find("xml addon") != std::string::npos;
	}

	inline std::vector<std::uint8_t> Decode(const std::string& a_text)
	{
		std::vector<std::uint8_t> out;
		std::uint32_t             buffer = 0;
		int                       bits = 0;
		for (char c : a_text) {
			int v = c >= 'A' && c <= 'Z' ? c - 'A' :
			        c >= 'a' && c <= 'z' ? c - 'a' + 26 :
			        c >= '0' && c <= '9' ? c - '0' + 52 :
			        c == '+'             ? 62 :
			        c == '/'             ? 63 :
			                               -1;
			if (v < 0) {
				continue;
			}
			buffer = (buffer << 6) | v;
			bits += 6;
			if (bits >= 8) {
				bits -= 8;
				out.push_back(static_cast<std::uint8_t>(buffer >> bits));
			}
		}
		return out;
	}

	// direction from the wearer to the onlooker: x to the wearer's right, y ahead of them
	struct View
	{
		float x = 0, y = 0;
	};

	struct Point
	{
		std::size_t zone = 0;
		std::string part;
		float       nx = 0, ny = 0;  // which way the skin faces
	};

	struct Item
	{
		std::vector<std::uint8_t> covers, skin;
	};

	inline bool Bit(const std::vector<std::uint8_t>& a_bits, std::size_t i)
	{
		return i / 8 < a_bits.size() && (a_bits[i / 8] & (0x80 >> (i % 8)));
	}

	class Data
	{
	public:
		// empty string on success, otherwise what went wrong
		std::string Load(const std::string& a_path)
		{
			std::ifstream file(a_path);
			if (!file) {
				return "cannot open " + a_path;
			}
			try {
				const auto json = nlohmann::json::parse(file);
				_zones = json.at("zones").get<std::vector<std::string>>();
				_points.clear();
				_items.clear();
				for (const auto& p : json.at("points")) {
					Point point{ p.at(3).get<std::size_t>(), p.at(4).get<std::string>() };
					if (p.size() > 6) {
						point.nx = p.at(5).get<float>();
						point.ny = p.at(6).get<float>();
					}
					_points.push_back(point);
				}
				for (const auto& [key, v] : json.at("items").items()) {
					_items[Key(key)] = { Decode(v.at("covers")), Decode(v.at("skin")) };
				}
			} catch (const std::exception& e) {
				_points.clear();
				return std::string("damaged coverage.json: ") + e.what();
			}
			return "";
		}

		// Groups are optional: without the file the readout lists single zones only
		void LoadGroups(const std::string& a_path)
		{
			_groups.clear();
			_always.clear();
			_groupProblem.clear();
			std::ifstream file(a_path);
			if (!file) {
				return;
			}
			try {
				const auto json = nlohmann::ordered_json::parse(file);
				for (const auto& [name, zones] : json.at("groups").items()) {
					_groups.push_back({ name, zones.get<std::vector<std::string>>() });
				}
				_always = json.value("always", std::vector<std::string>{});
			} catch (const std::exception& e) {
				_groups.clear();
				_always.clear();
				_groupProblem = std::string("damaged groups.json: ") + e.what();
			}
		}

		struct Counts
		{
			std::vector<int>         total, visible, lost, all;  // all: also the points turned away
			std::vector<std::string> notScanned;
		};

		// how bare each zone and each group is, in percent; unknown ones are left out
		std::map<std::string, int> Values(const std::vector<Worn>& a_worn, const View* a_view = nullptr) const
		{
			const auto                 c = Count(a_worn, a_view);
			std::map<std::string, int> out;
			auto                       put = [&](const std::string& a_name, int a_bare, int a_known, int a_total, int a_all) {
				// mostly unknown is unknown, and a sliver seen from the side or behind says nothing
				if (a_known > 0 && a_known * 2 >= a_total && a_total * 10 >= a_all * 3) {
					out[a_name] = static_cast<int>(std::lround(100.0 * a_bare / a_known));
				}
			};
			for (std::size_t z = 0; z < _zones.size(); ++z) {
				put(_zones[z], c.visible[z], c.total[z] - c.lost[z], c.total[z], c.all[z]);
			}
			for (const auto& [group, names] : _groups) {
				int bare = 0, known = 0, total = 0, all = 0;
				for (const auto& name : names) {
					if (const auto z = Zone(name); z < _zones.size()) {
						bare += c.visible[z];
						known += c.total[z] - c.lost[z];
						total += c.total[z];
						all += c.all[z];
					}
				}
				put(group, bare, known, total, all);
			}
			return out;
		}

		Counts Count(const std::vector<Worn>& a_worn, const View* a_view = nullptr) const
		{
			std::vector<const Item*> items;
			std::vector<std::string> notScanned;
			std::uint32_t            taken = 0, unknown = 0;
			for (const auto& worn : a_worn) {
				bool found = false, relevant = false;
				for (const auto& model : worn.models) {
					const auto key = Key(model);
					if (Ignored(key)) {
						continue;
					}
					relevant = true;
					if (auto it = _items.find(key); it != _items.end()) {
						items.push_back(&it->second);
						found = true;
					}
				}
				if (!relevant) {
					continue;
				}
				taken |= worn.slots;
				if (!found) {
					unknown |= worn.slots;
					// rings, amulets, circlets and hair cover too little to mention
					constexpr std::uint32_t minor = (1u << 1) | (1u << 5) | (1u << 6) | (1u << 11) | (1u << 12);
					if (worn.slots & ~minor) {
						notScanned.push_back(worn.name + " (" + (worn.models.empty() ? "" : worn.models.front()) + ")");
					}
				}
			}

			std::vector<int> total(_zones.size()), visible(_zones.size()), lost(_zones.size()), all(_zones.size());
			for (std::size_t i = 0; i < _points.size(); ++i) {
				const auto& [zone, part, nx, ny] = _points[i];
				const auto slot = part == "hands" ? kHands : part == "feet" ? kFeet : kBody;
				if (zone >= _zones.size()) {
					continue;
				}
				all[zone]++;
				if (a_view && (nx != 0 || ny != 0) && nx * a_view->x + ny * a_view->y < 0.2f) {
					continue;  // turned away from the onlooker
				}
				total[zone]++;
				// without its scan we cannot say what a body, glove or boot item leaves bare
				if (unknown & slot) {
					lost[zone]++;
					continue;
				}
				bool skin = !(taken & slot), covered = false;
				for (auto item : items) {
					skin = skin || Bit(item->skin, i);
					covered = covered || Bit(item->covers, i);
				}
				visible[zone] += skin && !covered;
			}
			return { total, visible, lost, all, notScanned };
		}

		std::string Report(const std::vector<Worn>& a_worn, const View* a_view = nullptr) const
		{
			const auto [total, visible, lost, all, notScanned] = Count(a_worn, a_view);

			std::string bare, partly, unsure;
			auto        add = [](std::string& list, const std::string& what) { list += (list.empty() ? "" : ", ") + what; };
			for (std::size_t z = 0; z < _zones.size(); ++z) {
				if (!total[z]) {
					continue;
				}
				const double share = static_cast<double>(visible[z]) / (std::max)(1, total[z] - lost[z]);  // of what we know
				if (total[z] * 10 < all[z] * 3) {
					continue;  // hardly any of it faces the onlooker
				}
				if ((total[z] - lost[z]) * 2 < total[z]) {
					add(unsure, _zones[z]);
				} else if (share >= 0.75) {
					add(bare, _zones[z]);
				} else if (share >= 0.2) {
					add(partly, _zones[z] + " " + std::to_string(std::lround(share * 100)) + "%");
				}
			}

			std::string out = GroupLines(total, visible, lost);
			out += "Bare: " + (bare.empty() ? "nothing" : bare);
			out += "\nPartly: " + (partly.empty() ? "nothing" : partly);
			if (!unsure.empty()) {
				out += "\nUnknown: " + unsure;
			}
			for (const auto& name : notScanned) {
				out += "\nNot scanned: " + name;
			}
			return out;
		}

	private:
		static std::string Percent(int a_part, int a_whole)
		{
			return std::to_string(std::lround(100.0 * a_part / a_whole)) + "%";
		}

		std::size_t Zone(const std::string& a_name) const
		{
			return std::find(_zones.begin(), _zones.end(), a_name) - _zones.begin();
		}

		std::string GroupLines(const std::vector<int>& total, const std::vector<int>& visible, const std::vector<int>& lost) const
		{
			std::string out = _groupProblem.empty() ? "" : _groupProblem + "\n";
			for (const auto& [group, names] : _groups) {
				int                                      known = 0, bare = 0, missing = 0;
				std::vector<std::pair<int, std::string>> parts;
				for (const auto& name : names) {
					const auto z = Zone(name);
					if (z == _zones.size()) {
						out += "groups.json: no zone called " + name + "\n";
						continue;
					}
					known += total[z] - lost[z];
					bare += visible[z];
					missing += lost[z];
					if (visible[z]) {
						parts.push_back({ visible[z], name });
					}
				}
				if (!known) {
					if (missing) {
						out += group + ": unknown\n";
					}
					continue;
				}
				out += group + ": " + Percent(bare, known);
				// name where most of the bare skin is
				if (bare * 20 >= known && bare * 20 < known * 19) {
					std::sort(parts.rbegin(), parts.rend());
					out += " (mostly " + parts[0].second;
					if (parts.size() > 1 && parts[0].first * 5 < bare * 3) {
						out += ", " + parts[1].second;
					}
					out += ")";
				}
				out += "\n";
			}
			// zones that matter however small they are
			std::string flags;
			for (const auto& name : _always) {
				const auto z = Zone(name);
				if (z < _zones.size() && total[z] > lost[z]) {
					flags += (flags.empty() ? "" : ", ") + name + " " + Percent(visible[z], total[z] - lost[z]);
				}
			}
			if (!flags.empty()) {
				out += "Watch: " + flags + "\n";
			}
			return out;
		}

		std::vector<std::pair<std::string, std::vector<std::string>>> _groups;
		std::vector<std::string>                                      _always;
		std::string                                                   _groupProblem;
		std::vector<std::string>                         _zones;
		std::vector<Point>                               _points;
		std::map<std::string, Item>                      _items;
	};
}
