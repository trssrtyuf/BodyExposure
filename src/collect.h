// Copies every wearable female mesh, as the game itself would load it (loose or from a BSA).
#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include "coverage.h"

#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace collect
{
	namespace fs = std::filesystem;

	// a_mesh is relative to Data/meshes
	inline bool Copy(const std::string& a_mesh, const fs::path& a_to)
	{
		RE::BSResourceNiBinaryStream file("meshes\\" + a_mesh);
		if (!file.good() || !file.stream) {
			return false;
		}
		const auto size = file.stream->totalSize;
		if (!size) {
			return false;
		}
		std::vector<char> data(size);
		if (!file.read(data.data(), size)) {
			return false;
		}
		std::error_code error;
		fs::create_directories(a_to.parent_path(), error);
		std::ofstream out(a_to, std::ios::binary);
		out.write(data.data(), data.size());
		return static_cast<bool>(out);
	}

	// lower case, backslashes, without a leading "data\" or "meshes\"
	inline std::string Clean(std::string s)
	{
		for (auto& c : s) {
			c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		for (const std::string prefix : { "data\\", "meshes\\" }) {
			if (s.rfind(prefix, 0) == 0) {
				s.erase(0, prefix.size());
			}
		}
		return s;
	}

	inline std::string Run()
	{
		auto folder = SKSE::log::log_directory();
		auto data = RE::TESDataHandler::GetSingleton();
		auto player = RE::PlayerCharacter::GetSingleton();
		if (!folder || !data || !player || !player->GetRace()) {
			return "Cannot collect now. Load a save first.";
		}
		const auto target = *folder / "BodyExposure";

		int body = 0;
		for (const std::string name : { "femalebody_1.nif", "femalehands_1.nif", "femalefeet_1.nif" }) {
			body += Copy("actors\\character\\character assets\\" + name, target / "body" / name);
		}

		std::set<std::string> meshes;
		for (auto armor : data->GetFormArray<RE::TESObjectARMO>()) {
			if (!armor) {
				continue;
			}
			for (auto addon : armor->armorAddons) {
				if (addon && addon->IsValidRace(player->GetRace())) {
					const auto mesh = Clean(addon->bipedModels[1].GetModel());
					if (!mesh.empty() && !coverage::Ignored(coverage::Key(mesh))) {
						meshes.insert(mesh);
					}
				}
			}
		}

		int copied = 0, missing = 0;
		for (const auto& mesh : meshes) {
			if (Copy(mesh, target / "meshes" / mesh)) {
				++copied;
			} else {
				++missing;
				SKSE::log::info("could not read: {}", mesh);
			}
		}
		return std::format("Collected {} meshes ({} could not be read), {} of 3 body files.\n{}",
			copied, missing, body, target.string());
	}
}
