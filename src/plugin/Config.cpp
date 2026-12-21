// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Config.h"
#include "UiLook.h"
#include "Ini.h"

namespace Config
{
	namespace
	{
		Values      g_values;
		std::set<std::string> g_tipsSeen;
		Ini::File   g_ini{ "Hearthenchant.ini" };  // (read and written as a file: see Ini.h)

		std::string Str(const char* a_section, const char* a_key, const char* a_def)
		{
			std::string s = g_ini.Get(a_section, a_key, a_def);
			if (const auto c = s.find_first_of(";#"); c != std::string::npos) {
				s.resize(c);
			}
			while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
				s.pop_back();
			}
			return s;
		}
		float Float(const char* a_section, const char* a_key, float a_def)
		{
			const auto s = Str(a_section, a_key, "");
			if (s.empty()) {
				return a_def;
			}
			try {
				return std::stof(s);
			} catch (...) {
				return a_def;
			}
		}
		bool Bool(const char* a_section, const char* a_key, bool a_def)
		{
			const auto s = Str(a_section, a_key, "");
			if (s.empty()) {
				return a_def;
			}
			return s == "1" || _stricmp(s.c_str(), "true") == 0 || _stricmp(s.c_str(), "on") == 0;
		}
	}

	const Values& Get() { return g_values; }

	bool TipSeen(const char* a_name) { return g_tipsSeen.count(a_name) > 0; }
	void MarkTipSeen(const char* a_name)
	{
		if (g_tipsSeen.insert(a_name).second) {
			if (!g_ini.Set("Tips", a_name, "1")) {
				spdlog::error("Could not save the tips seen: {}", g_ini.LastError());
			}
		}
	}
	void ResetTips()
	{
		g_tipsSeen.clear();
		if (!g_ini.RemoveSection("Tips")) {
			spdlog::error("Could not reset the tips: {}", g_ini.LastError());
		}
	}
	Values&       Edit() { return g_values; }

	void Save()
	{
		const auto& v = g_values;
		std::vector<std::tuple<std::string, std::string, std::string>> puts;
		auto put = [&puts](const char* a_section, const char* a_key, const std::string& a_value) {
			puts.emplace_back(a_section, a_key, a_value);
		};
		auto f = [](float a_v) { return fmt::format("{:.2f}", a_v); };
		auto b = [](bool a_v) { return std::string(a_v ? "1" : "0"); };
		put("General", "Enabled", b(v.enabled));
		put("General", "Ask", b(v.ask));
		put("General", "GemPuzzle", b(v.gemPuzzle));
		put("General", "EasyGems", b(v.easyGems));
		put("Rewards", "Flawed", f(v.flawed));
		put("Rewards", "Fine", f(v.fine));
		put("Rewards", "Superb", f(v.superb));
		put("Rewards", "Flawless", f(v.flawless));
		put("Rewards", "ChargeFromSoul", b(v.chargeFromSoul));
		put("Rewards", "XpBonus", f(v.xpBonus));
		put("Rewards", "LevelXp", f(v.levelXp));
		put("Play", "LineWidth", f(v.lineWidth));
		put("Play", "MouseSpeed", f(v.mouseSpeed));
		put("Play", "StickSpeed", f(v.stickSpeed));
		put("Play", "UiScale", f(v.uiScale));
		put("Play", "Sound", b(v.sound));
		put("Play", "Master", f(v.master));
		put("Play", "Volume", f(v.volume));
		put("Play", "Ambience", f(v.ambience));
		put("Play", "EffectsVolume", f(v.effectsVolume));
		for (const auto& [name, lv] : v.soundLevels) {
			put("Sounds", name.c_str(), f(lv));
		}
		put("Play", "Hints", b(v.hints));
		put("Play", "Rumble", b(v.rumble));
		put("Play", "Tips", b(v.tips));
		put("Play", "ControllerButtons", v.padStyle == 1 ? "PlayStation" : "Xbox");
		put("Look", "Interface", UiLook::kIni[std::clamp(v.uiStyle, 0, 3)]);
		put("Look", "Glow", f(v.glow));
		put("Look", "Dust", f(v.dust));
		put("Look", "Zoom", f(v.zoom));
		put("Debug", "LogInput", b(v.logInput));
		const bool ok = g_ini.Change([&puts](Ini::File::Edit& a_e) {
			for (const auto& [sec, key, val] : puts) {
				a_e.Set(sec, key, val);
			}
		});
		if (ok) {
			spdlog::info("Settings saved to {}", Ini::File::Text(g_ini.Path()));
		} else {
			spdlog::error("Settings NOT saved: {}", g_ini.LastError());
		}
}

	void Load()
	{
		g_ini.Load();
		Values v;
		v.enabled = Bool("General", "Enabled", v.enabled);
		v.ask = Bool("General", "Ask", v.ask);
		v.gemPuzzle = Bool("General", "GemPuzzle", v.gemPuzzle);
		v.easyGems = Bool("General", "EasyGems", v.easyGems);
		v.flawed = std::clamp(Float("Rewards", "Flawed", v.flawed), -50.0f, 0.0f);
		v.fine = std::clamp(Float("Rewards", "Fine", v.fine), 0.0f, 100.0f);
		v.superb = std::clamp(Float("Rewards", "Superb", v.superb), 0.0f, 100.0f);
		v.flawless = std::clamp(Float("Rewards", "Flawless", v.flawless), 0.0f, 100.0f);
		v.chargeFromSoul = Bool("Rewards", "ChargeFromSoul", v.chargeFromSoul);
		v.xpBonus = std::clamp(Float("Rewards", "XpBonus", v.xpBonus), 0.0f, 200.0f);
		v.levelXp = std::clamp(Float("Rewards", "LevelXp", v.levelXp), 0.0f, 100.0f);
		v.lineWidth = std::clamp(Float("Play", "LineWidth", v.lineWidth), 0.5f, 2.0f);
		v.mouseSpeed = std::clamp(Float("Play", "MouseSpeed", v.mouseSpeed), 0.1f, 5.0f);
		v.stickSpeed = std::clamp(Float("Play", "StickSpeed", v.stickSpeed), 0.2f, 3.0f);
		v.uiScale = std::clamp(Float("Play", "UiScale", v.uiScale), 0.5f, 2.0f);
		v.sound = Bool("Play", "Sound", v.sound);
		v.master = std::clamp(Float("Play", "Master", v.master), 0.0f, 1.0f);
		v.volume = std::clamp(Float("Play", "Volume", v.volume), 0.0f, 2.0f);
		v.ambience = std::clamp(Float("Play", "Ambience", v.ambience), 0.0f, 2.0f);
		v.effectsVolume = std::clamp(Float("Play", "EffectsVolume", v.effectsVolume), 0.0f, 2.0f);
		v.soundLevels.clear();
		for (const char* name : kSoundNames) {
			const float lv = Float("Sounds", name, -1.0f);
			if (lv >= 0.0f) {
				v.soundLevels[name] = std::clamp(lv, 0.0f, 2.0f);
			}
		}
		v.hints = Bool("Play", "Hints", v.hints);
		v.rumble = Bool("Play", "Rumble", v.rumble);
		v.tips = Bool("Play", "Tips", v.tips);
		{
			const auto pad = Str("Play", "ControllerButtons", "Xbox");
			v.padStyle = _stricmp(pad.c_str(), "PlayStation") == 0 || _stricmp(pad.c_str(), "PS") == 0 ? 1 : 0;
		}
		{
			const int s = UiLook::FromIni(Str("Look", "Interface", "Forged"));
			v.uiStyle = s < 0 ? 0 : s;
		}
		v.glow = std::clamp(Float("Look", "Glow", v.glow), 0.0f, 2.0f);
		v.dust = std::clamp(Float("Look", "Dust", v.dust), 0.0f, 2.0f);
		v.zoom = std::clamp(Float("Look", "Zoom", v.zoom), 0.5f, 2.0f);
		{
			g_tipsSeen.clear();
			for (const auto& [key, val] : g_ini.Section("Tips")) {
				if (val != "0") {
					g_tipsSeen.insert(key);
				}
			}
		}
		v.logInput = Bool("Debug", "LogInput", v.logInput);
		g_values = v;
		spdlog::info("Settings: {}, {}, gems {}, line width {:.2f}, ui {:.2f}", v.enabled ? "on" : "off (the game's own enchanter)",
			v.ask ? "asks each time" : "always by hand", v.gemPuzzle ? "on" : "off", v.lineWidth, v.uiScale);
}
}
