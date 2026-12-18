// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// The settings page in SKSE Menu Framework (if it's installed): every INI setting, changed live, saved to the INI.
#include "Menu.h"
#include "Config.h"
#include "Lang.h"
#include "Audio.h"
#include "GameSound.h"

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "SKSEMenuFramework.h"

namespace Menu
{
	namespace
	{
		namespace UI = ImGuiMCP;

		bool g_dirty = false;

		void Hint(const char* a_english)
		{
			UI::TextDisabled("%s", Tr(a_english).c_str());
			UI::Spacing();
		}
		void Changed(bool a_changed) { g_dirty |= a_changed; }
		// a label in the player's language, the English kept as its id (so a translation doesn't move its setting)
		std::string L(const char* a_english) { return Tr(a_english) + "##" + a_english; }

		// a choice of a few, by name
		void Choice(const char* a_label, int& a_value, std::initializer_list<const char*> a_names)
		{
			const auto* names = a_names.begin();
			const int   n = static_cast<int>(a_names.size()), cur = std::clamp(a_value, 0, n - 1);
			if (UI::BeginCombo(L(a_label).c_str(), Tr(names[cur]).c_str())) {
				for (int k = 0; k < n; ++k) {
					if (UI::Selectable(L(names[k]).c_str(), cur == k)) {
						a_value = k;
						g_dirty = true;
					}
				}
				UI::EndCombo();
			}
		}

		void __stdcall Settings()
		{
			auto& v = Config::Edit();
			UI::SeparatorText("Hearthenchant");
			Changed(UI::Checkbox(L("Enchant by hand at the arcane enchanter").c_str(), &v.enabled));
			Hint("Off: the enchanter is the game's own.");
			Changed(UI::Checkbox(L("Ask each time").c_str(), &v.ask));
			Hint("After each enchantment: Quick (the game's own) or Enchant by Hand. Off: always by hand.");
			Changed(UI::Checkbox(L("Wake the soul with the three gems").c_str(), &v.gemPuzzle));
			Hint("Off: straight to the rune.");
			if (v.gemPuzzle) {
				Changed(UI::Checkbox(L("Easy gems").c_str(), &v.easyGems));
				Hint("Each gem turns on its own, and one turn sets it right.");
			}
			UI::SeparatorText(L("What it earns").c_str());
			Changed(UI::SliderFloat(L("Flawed").c_str(), &v.flawed, -50.0f, 0.0f, "%.0f%%"));
			Changed(UI::SliderFloat(L("Fine").c_str(), &v.fine, 0.0f, 50.0f, "%.0f%%"));
			Changed(UI::SliderFloat(L("Superb").c_str(), &v.superb, 0.0f, 75.0f, "%.0f%%"));
			Changed(UI::SliderFloat(L("Flawless").c_str(), &v.flawless, 0.0f, 100.0f, "%.0f%%"));
			Hint("The enchantment's strength at each quality, on top of what the game made. Plain is the game's own.");
			Changed(UI::Checkbox(L("A weapon's charge grows with the soul left").c_str(), &v.chargeFromSoul));
			Changed(UI::SliderFloat(L("Experience bonus").c_str(), &v.xpBonus, 0.0f, 100.0f, "+%.0f%%"));
			Hint("How much more Enchanting experience an enchantment finished by hand earns than the game's own.");
			Changed(UI::SliderFloat(L("Level experience").c_str(), &v.levelXp, 0.0f, 50.0f, "%.0f"));
			Hint("Character level experience for each Flawless enchantment finished by hand (Superb three quarters, Fine half, Plain a quarter, Flawed none). A skill going up a level gives as much as its new level.");
			UI::SeparatorText(L("Controls and sound").c_str());
			Changed(UI::SliderFloat(L("Line width").c_str(), &v.lineWidth, 0.5f, 2.0f, "%.2f"));
			Hint("How far off the line still counts. Above 1 is easier.");
			Changed(UI::SliderFloat(L("Mouse speed").c_str(), &v.mouseSpeed, 0.2f, 3.0f, "%.2f"));
			Changed(UI::SliderFloat(L("Stick speed").c_str(), &v.stickSpeed, 0.2f, 3.0f, "%.2f"));
			Hint("How fast the controller's left stick moves the soul's wisp.");
			Changed(UI::SliderFloat(L("Interface size").c_str(), &v.uiScale, 0.6f, 1.6f, "%.2f"));
			Changed(UI::SliderFloat(L("Zoom").c_str(), &v.zoom, 0.6f, 1.6f, "%.2f"));
			Changed(UI::SliderFloat(L("Glow").c_str(), &v.glow, 0.0f, 2.0f, "%.2f"));
			Hint("How much the rune's light blooms.");
			Changed(UI::SliderFloat(L("Dust in the candlelight").c_str(), &v.dust, 0.0f, 2.0f, "%.2f"));
			Changed(UI::Checkbox(L("Sound").c_str(), &v.sound));
			{
				float pct = v.master * 100.0f;
				if (UI::SliderFloat(L("Sound volume").c_str(), &pct, 0.0f, 100.0f, "%.0f%%")) {
					v.master = pct / 100.0f;
					g_dirty = true;
				}
			}
			Changed(UI::SliderFloat(L("Enchanting and magic").c_str(), &v.volume, 0.0f, 2.0f, "%.2f"));
			Changed(UI::SliderFloat(L("The soul's hum").c_str(), &v.ambience, 0.0f, 2.0f, "%.2f"));
			Changed(UI::SliderFloat(L("Bells and clicks").c_str(), &v.effectsVolume, 0.0f, 2.0f, "%.2f"));
			if (UI::CollapsingHeader(L("Each sound on its own").c_str())) {
				Hint("Every sound the enchanting makes. 100% is as it comes, 0% off, 200% twice as loud; on top of the sliders above. Play tries it.");
				if (UI::Button(L("All back to as they come").c_str())) {
					v.soundLevels.clear();
					g_dirty = true;
				}
				for (int g = 0; g < static_cast<int>(std::size(Config::kSoundGroups)); ++g) {
					UI::SeparatorText(L(Config::kSoundGroups[g]).c_str());
					for (std::size_t k = 0; k < std::size(Config::kSoundNames); ++k) {
						if (Config::kSoundGroup[k] != g) {
							continue;
						}
						const std::string name = Config::kSoundNames[k];
						UI::PushID(static_cast<int>(k));
						if (UI::Button(L("Play").c_str())) {
							// tried on the main thread (the game's own are read from its archives there)
							const std::string test = Config::kSoundTest[k];
							SKSE::GetTaskInterface()->AddTask([test] {
								Audio::Ready();
								if (test.rfind("sound\\", 0) == 0) {
									GameSound::Play(test.c_str(), 0.8f);
								} else {
									Audio::Play({ test, 0.8f, 1.0f });
								}
							});
						}
						UI::SameLine();
						float pct = (v.soundLevels.count(name) ? v.soundLevels[name] : Config::Values::kSoundDefault) * 100.0f;
						if (UI::SliderFloat(L(Config::kSoundLabels[k]).c_str(), &pct, 0.0f, 200.0f, "%.0f%%")) {
							v.soundLevels[name] = pct / 100.0f;
							g_dirty = true;
						}
						UI::PopID();
					}
				}
			}
			Changed(UI::Checkbox(L("Show what to do next").c_str(), &v.hints));
			Changed(UI::Checkbox(L("Controller rumble").c_str(), &v.rumble));
			{
				const char* styles[] = { "Xbox", "PlayStation" };
				if (UI::BeginCombo(L("Controller buttons").c_str(), styles[v.padStyle == 1 ? 1 : 0])) {
					for (int k = 0; k < 2; ++k) {
						if (UI::Selectable(styles[k], v.padStyle == k)) {
							v.padStyle = k;
							g_dirty = true;
						}
					}
					UI::EndCombo();
				}
			}
			{
				const std::string styles[] = { L("Forged"), L("Dear Diary"), L("Skyrim"), L("SkyUI") };
				if (UI::BeginCombo(L("Interface style").c_str(), styles[std::clamp(v.uiStyle, 0, 3)].c_str())) {
					for (int k = 0; k < 4; ++k) {
						if (UI::Selectable(styles[k].c_str(), v.uiStyle == k)) {
							v.uiStyle = k;
							g_dirty = true;
						}
					}
					UI::EndCombo();
				}
				Hint("How the mod's gauges, cards, bars and prompts look. Forged: its own smoke-black bands and bone text. Dear Diary: black pages in thin bronze frames, warm peach text. Skyrim: the game's own bands and white type. SkyUI: flat black panels in thin grey lines, white type, the chosen one a light bar.");
			}
			UI::SeparatorText(L("Language").c_str());
			{
				const auto file = Lang::File();
				UI::TextDisabled("%s", (file.empty() ? TrF("{}: no translation file, the enchanter speaks English", Lang::Language())
				                                     : TrF("{}: {} lines from {}", Lang::Language(), Lang::Count(), file)).c_str());
				if (UI::Button(L("Reload the translation").c_str())) {
					Lang::Load();
				}
				Hint("Translations go in Data\\SKSE\\Plugins\\Hearthenchant\\Translations (Hearthenchant_ENGLISH.txt there is the template). Hearthenchant.log lists the lines not translated yet.");
			}
			UI::Separator();
			Changed(UI::Checkbox(L("Debug: log the keys and buttons").c_str(), &v.logInput));
			UI::Spacing();
			UI::Separator();
			if (UI::Button(L("Save to Hearthenchant.ini").c_str())) {
				Config::Save();
				g_dirty = false;
			}
			UI::SameLine();
			if (UI::Button(L("Undo changes").c_str())) {
				Config::Load();
				g_dirty = false;
			}
			if (g_dirty) {
				UI::SameLine();
				UI::TextDisabled("%s", Tr("(not saved yet: changes last until you quit)").c_str());
			}
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled()) {
			spdlog::info("SKSE Menu Framework not installed: settings are in Hearthenchant.ini");
			return;
		}
		SKSEMenuFramework::SetSection("Hearthenchant");
		SKSEMenuFramework::AddSectionItem("Settings", Settings);
		spdlog::info("Settings page added to SKSE Menu Framework");
	}
}
