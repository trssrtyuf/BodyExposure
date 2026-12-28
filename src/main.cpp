#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <format>
#include <set>
#include <string>

namespace
{
	constexpr std::uint32_t kReportKey = 0x44;  // F10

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

	void ListArmor(RE::Actor* a_actor)
	{
		auto base = a_actor->GetActorBase();
		auto race = a_actor->GetRace();
		if (!base || !race) {
			return;
		}
		const int sex = base->GetSex() == RE::SEX::kFemale ? 1 : 0;

		std::set<RE::TESObjectARMO*> seen;
		Out("-- Worn items --");
		for (std::uint32_t bit = 0; bit < 32; ++bit) {
			const auto slot = static_cast<RE::BGSBipedObjectForm::BipedObjectSlot>(1u << bit);
			auto       armor = a_actor->GetWornArmor(slot);
			if (!armor || !seen.insert(armor).second) {
				continue;
			}
			Out(std::format("slot {}: {} [{:08X}]", 30 + bit, armor->GetName(), armor->GetFormID()));
			for (auto addon : armor->armorAddons) {
				if (addon && addon->IsValidRace(race)) {
					Out(std::format("    model: {}", addon->bipedModels[sex].GetModel()));
				}
			}
		}
	}

	// What is really loaded on the actor, which is what the rays will test later
	void ListShapes(RE::Actor* a_actor)
	{
		auto root = a_actor->Get3D(false);
		if (!root) {
			Out("No 3D loaded for this actor");
			return;
		}

		Out("-- Loaded mesh shapes --");
		RE::BSVisit::TraverseScenegraphGeometries(root, [](RE::BSGeometry* a_geometry) {
			auto& data = a_geometry->GetGeometryRuntimeData();
			auto  shape = a_geometry->AsTriShape();
			auto  lighting = netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get());

			const bool skin = lighting && lighting->material &&
			                  lighting->material->GetFeature() == RE::BSShaderMaterial::Feature::kFaceGenRGBTint;

			Out(std::format("{} | vertices {}{}{}",
				a_geometry->name.c_str(),
				shape ? shape->GetTrishapeRuntimeData().vertexCount : 0,
				skin ? " | SKIN" : "",
				data.alphaProperty ? " | has transparency settings" : ""));
			return RE::BSVisit::BSVisitControl::kContinue;
		});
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
		ListArmor(actor);
		ListShapes(actor);
		const auto note = std::format("Body Exposure: listed {}", name);
		RE::SendHUDMessage::ShowHUDMessage(note.c_str());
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
			}
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	return SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
}
