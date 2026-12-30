// What an actor is wearing.
#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include "coverage.h"

#include <cmath>
#include <format>
#include <set>
#include <vector>

namespace worn
{
	inline coverage::View Seen(RE::TESObjectREFR* a_wearer, RE::TESObjectREFR* a_onlooker)
	{
		const auto  d = a_onlooker->GetPosition() - a_wearer->GetPosition();
		const float a = a_wearer->GetAngleZ();  // heading, clockwise from north
		const float x = d.x * std::cos(a) - d.y * std::sin(a);
		const float y = d.x * std::sin(a) + d.y * std::cos(a);
		const float length = std::sqrt(x * x + y * y);
		return length > 1 ? coverage::View{ x / length, y / length } : coverage::View{ 0, 1 };
	}

	inline std::vector<coverage::Worn> Get(RE::Actor* a_actor, bool a_log, std::size_t* a_signature = nullptr)
	{
		std::vector<coverage::Worn> result;
		auto                        base = a_actor->GetActorBase();
		auto                        race = a_actor->GetRace();
		if (!base || !race) {
			return result;
		}
		const int sex = base->GetSex() == RE::SEX::kFemale ? 1 : 0;

		std::set<RE::TESObjectARMO*> seen;
		std::size_t                  signature = 0;
		for (std::uint32_t bit = 0; bit < 32; ++bit) {
			const auto slot = static_cast<RE::BGSBipedObjectForm::BipedObjectSlot>(1u << bit);
			auto       armor = a_actor->GetWornArmor(slot);
			if (!armor || !seen.insert(armor).second) {
				continue;
			}
			signature = signature * 1000003u + armor->GetFormID();
			coverage::Worn item{ armor->GetName(), armor->GetSlotMask().underlying(), {} };
			for (auto addon : armor->armorAddons) {
				if (addon && addon->IsValidRace(race)) {
					const std::string model = addon->bipedModels[sex].GetModel();
					if (!model.empty()) {
						item.models.push_back(model);
					}
				}
			}
			if (a_log) {
				SKSE::log::info("slot {}: {} {}", 30 + bit, item.name, item.models.empty() ? "" : item.models.front());
			}
			result.push_back(std::move(item));
		}
		if (a_signature) {
			*a_signature = signature;
		}
		return result;
	}
}
