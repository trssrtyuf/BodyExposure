// Has an NPC say a line from BodyExposure.esp, if it is installed.
#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <nlohmann/json.hpp>

#include <format>
#include <fstream>
#include <string>

namespace speech
{
	inline bool Say(RE::Actor* a_actor, const std::string& a_line)
	{
		std::ifstream file("Data/SKSE/Plugins/BodyExposure/voice.json");
		if (!file) {
			return false;
		}
		RE::FormID  topicID = 0, infoID = 0;
		std::string plugin;
		try {
			const auto  json = nlohmann::json::parse(file);
			const auto& entry = json.at("lines").at(a_line);
			plugin = json.at("plugin").get<std::string>();
			topicID = entry.at("topic").get<RE::FormID>();
			infoID = entry.at("info").get<RE::FormID>();
		} catch (const std::exception&) {
			SKSE::log::info("no voiced topic for this line, run make_esp.py again: {}", a_line);
			return false;
		}

		auto data = RE::TESDataHandler::GetSingleton();
		auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		auto topic = data ? data->LookupForm<RE::TESTopic>(topicID, plugin) : nullptr;
		if (!topic || !vm) {
			SKSE::log::info("{} is not loaded", plugin);
			return false;
		}

		// call the script function ObjectReference.Say on this actor
		const auto handle = vm->GetObjectHandlePolicy()->GetHandleForObject(a_actor->GetFormType(), a_actor);
		RE::BSTSmartPointer<RE::BSScript::Object> object;
		if (!vm->FindBoundObject(handle, "ObjectReference", object)) {
			if (!vm->CreateObject("ObjectReference", object) || !object) {
				return false;
			}
			vm->GetObjectBindPolicy()->BindObject(object, handle);
		}
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
		auto args = RE::MakeFunctionArguments(static_cast<RE::TESTopic*>(topic), static_cast<RE::Actor*>(nullptr), false);
		if (!vm->DispatchMethodCall(object, "Say", args, callback)) {
			return false;
		}

		// for recording: the file the game will look for
		const auto base = a_actor->GetActorBase();
		const auto voice = base ? base->GetVoiceType() : nullptr;
		if (voice) {
			const auto form = data->LookupForm(infoID, plugin);
			SKSE::log::info("voice type {} -> Sound/Voice/{}/{}/BExp_BExL{:03}_{:08x}_1.fuz{}",
				voice->GetFormEditorID(), plugin, voice->GetFormEditorID(),
				(infoID - 2 - 0x801) / 3, infoID, form ? "" : " (line missing from the esp)");
		}
		return true;
	}
}
