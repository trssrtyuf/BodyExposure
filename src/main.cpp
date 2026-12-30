#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include "collect.h"
#include "comments.h"
#include "coverage.h"
#include "worn.h"

#include <format>
#include <set>
#include <string>

namespace
{
	constexpr std::uint32_t kReportKey = 0x44;   // F10
	constexpr std::uint32_t kCollectKey = 0x57;  // F11

	void Out(const std::string& a_line)
	{
		SKSE::log::info("{}", a_line);
		if (auto console = RE::ConsoleLog::GetSingleton()) {
			console->Print("%s", a_line.c_str());
		}
	}

	RE::Actor* PickActor()
	{
		if (auto pick = RE::CrosshairPickData::GetSingleton()) {
			if (auto ref = pick->GetActiveTarget().get()) {
				if (auto actor = ref->As<RE::Actor>()) {
					return actor;
				}
			}
		}
		return RE::PlayerCharacter::GetSingleton();
	}

	constexpr auto kDataFile = "Data/SKSE/Plugins/BodyExposure/coverage.json";

	void ShowReadout(RE::Actor* a_actor, const std::string& a_name, const std::vector<coverage::Worn>& a_worn)
	{
		auto base = a_actor->GetActorBase();
		if (!base || base->GetSex() != RE::SEX::kFemale) {
			RE::DebugMessageBox("Body Exposure only knows female bodies so far.");
			return;
		}
		// read again each time, so a new scan needs no restart
		coverage::Data data;
		const auto     problem = data.Load(kDataFile);
		data.LoadGroups("Data/SKSE/Plugins/BodyExposure/groups.json");
		// someone else: as seen from where you stand. Yourself: all the way round
		auto           player = RE::PlayerCharacter::GetSingleton();
		const bool     other = a_actor != player;
		const auto     view = other ? worn::Seen(a_actor, player) : coverage::View{};
		const auto*    from = other ? &view : nullptr;
		auto           text = a_name + (other ? " (from where you stand)" : "") + "\n" +
		                      (problem.empty() ? data.Report(a_worn, from) : problem);
		if (problem.empty()) {
			text += "\n" + comments::Explain(data.Values(a_worn, from));
		}
		Out(text);
		RE::DebugMessageBox(text.c_str());
	}

	void Report()
	{
		auto actor = PickActor();
		if (!actor) {
			return;
		}
		// Children are never inspected
		if (actor->IsChild()) {
			return;
		}
		const std::string name = actor->GetDisplayFullName();
		Out(std::format("===== Body Exposure: {} =====", name));
		ShowReadout(actor, name, worn::Get(actor, true));
	}

	void Collect()
	{
		const auto text = collect::Run();
		Out(text);
		RE::DebugMessageBox(text.c_str());
	}

	class InputSink : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			auto ui = RE::UI::GetSingleton();
			if (!a_events || !ui || ui->GameIsPaused()) {
				return RE::BSEventNotifyControl::kContinue;
			}
			for (auto event = *a_events; event; event = event->next) {
				auto button = event->AsButtonEvent();
				if (button && button->IsDown() &&
					button->GetDevice() == RE::INPUT_DEVICE::kKeyboard &&
					button->GetIDCode() == kReportKey) {
					// run on the game's main thread, not inside input handling
					SKSE::GetTaskInterface()->AddTask(Report);
				}
				if (button && button->IsDown() &&
					button->GetDevice() == RE::INPUT_DEVICE::kKeyboard &&
					button->GetIDCode() == kCollectKey) {
					SKSE::GetTaskInterface()->AddTask(Collect);
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		if (a_message->type == SKSE::MessagingInterface::kInputLoaded) {
			static InputSink sink;
			if (auto input = RE::BSInputDeviceManager::GetSingleton()) {
				input->AddEventSink(&sink);
				SKSE::log::info("Ready. Press F10 in game.");
				comments::Start();
			}
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	return SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
}
