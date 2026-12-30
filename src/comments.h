// Adults nearby remark on what they can see the player wearing, or not wearing.
#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include "coverage.h"
#include "rules.h"
#include "speech.h"
#include "worn.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <map>
#include <random>
#include <string>
#include <thread>

namespace comments
{
	using Clock = std::chrono::steady_clock;
	constexpr auto kFolder = "Data/SKSE/Plugins/BodyExposure/";

	inline rules::Book LoadBook(std::string* a_problem = nullptr)
	{
		rules::Book book;
		const auto  problem = book.Load(std::string(kFolder) + "comments.json");
		if (a_problem) {
			*a_problem = problem;
		}
		return book;
	}

	// for the F10 box
	inline std::string Explain(const std::map<std::string, int>& a_values)
	{
		std::string problem;
		const auto  book = LoadBook(&problem);
		if (!problem.empty()) {
			return problem;
		}
		const auto rule = book.Find(a_values, [](const std::string&) { return true; });
		return "Comments: " + (rule ? rule->name : std::string("nothing to remark on"));
	}

	inline bool CanSpeak(RE::Actor* a_actor, RE::Actor* a_player, float a_distance)
	{
		if (!a_actor || a_actor == a_player || a_actor->IsChild() || !a_actor->Is3DLoaded() || a_actor->IsDead()) {
			return false;
		}
		const auto race = a_actor->GetRace();
		if (!race || !race->HasKeywordByEditorID("ActorTypeNPC") || a_actor->IsInCombat() ||
			a_actor->IsHostileToActor(a_player) ||
			a_actor->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping ||
			a_actor->GetPosition().GetDistance(a_player->GetPosition()) > a_distance) {
			return false;
		}
		bool unused = false;
		return a_actor->HasLineOfSight(a_player, unused);
	}

	inline bool Is(RE::Actor* a_actor, const std::string& a_who)
	{
		if (a_who == "guard") {
			return a_actor->IsGuard();
		}
		const auto base = a_actor->GetActorBase();
		if (a_who == "female" || a_who == "male") {
			return base && (base->GetSex() == RE::SEX::kFemale) == (a_who == "female");
		}
		return a_who == "any";
	}

	// the scan results can be large: read them again only when a file has changed
	inline const coverage::Data* Cached()
	{
		namespace fs = std::filesystem;
		static coverage::Data     data;
		static fs::file_time_type scanned{}, grouped{};
		static bool               good = false;

		std::error_code   error;
		const std::string scan = std::string(kFolder) + "coverage.json", groups = std::string(kFolder) + "groups.json";
		const auto        scanTime = fs::last_write_time(scan, error);
		const auto        groupTime = fs::last_write_time(groups, error);
		if (scanTime != scanned || groupTime != grouped) {
			scanned = scanTime;
			grouped = groupTime;
			good = data.Load(scan).empty();
			data.LoadGroups(groups);
		}
		return good ? &data : nullptr;
	}

	// runs on the game's main thread every few seconds
	inline void Tick()
	{
		static auto                               next = Clock::now() + std::chrono::seconds(15);
		static std::map<RE::FormID, std::size_t> said;  // who has remarked on which outfit
		static std::mt19937                       random{ std::random_device{}() };

		auto ui = RE::UI::GetSingleton();
		auto player = RE::PlayerCharacter::GetSingleton();
		auto lists = RE::ProcessLists::GetSingleton();
		if (Clock::now() < next || !ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) ||
			!player || !player->Is3DLoaded() || !lists || player->IsChild() || player->IsInCombat()) {
			return;
		}
		const auto base = player->GetActorBase();
		if (!base || base->GetSex() != RE::SEX::kFemale) {
			return;
		}
		const auto book = LoadBook();
		if (book.rules.empty()) {
			return;
		}

		std::size_t outfit = 0;
		const auto  items = worn::Get(player, false, &outfit);
		const auto  data = Cached();
		if (!data) {
			next = Clock::now() + std::chrono::seconds(60);
			return;
		}

		RE::Actor*         speaker = nullptr;
		const rules::Rule* chosen = nullptr;
		float              nearest = book.distance;
		for (const auto& handle : lists->highActorHandles) {
			const auto actor = handle.get();
			if (!CanSpeak(actor.get(), player, nearest)) {
				continue;
			}
			const auto before = said.find(actor->GetFormID());
			if (before != said.end() && before->second == outfit) {
				continue;
			}
			const auto view = worn::Seen(player, actor.get());  // only what faces this onlooker
			const auto rule = book.Find(data->Values(items, &view), [&](const std::string& who) { return Is(actor.get(), who); });
			if (rule) {
				speaker = actor.get();
				chosen = rule;
				nearest = actor->GetPosition().GetDistance(player->GetPosition());
			}
		}
		if (!speaker) {
			return;
		}
		std::uniform_int_distribution<std::size_t> pick(0, chosen->lines.size() - 1);
		const auto& line = chosen->lines[pick(random)];
		const auto  text = std::format("{}: {}", speaker->GetDisplayFullName(), line);
		if (!speech::Say(speaker, line) || book.showText) {
			RE::SendHUDMessage::ShowHUDMessage(text.c_str());
		}
		SKSE::log::info("comment ({}): {}", chosen->name, text);
		said[speaker->GetFormID()] = outfit;
		next = Clock::now() + std::chrono::seconds(book.pause);
	}

	inline void Start()
	{
		static bool started = false;
		if (started) {
			return;
		}
		started = true;
		std::thread([] {
			while (true) {
				std::this_thread::sleep_for(std::chrono::seconds(3));
				SKSE::GetTaskInterface()->AddTask(Tick);
			}
		}).detach();
	}
}
