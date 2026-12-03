// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include <map>
#include <set>
#include <string>

// Data\SKSE\Plugins\Hearthenchant.ini
namespace Config
{
	// our own sounds that can be turned up or down one by one (the game's own enchanting sounds follow the sliders):
	// their names and what the settings page calls them
	inline constexpr const char* kSoundNames[] = { "bell", "hiss", "spill", "gem", "crack", "fire", "frost", "shock", "arcane" };
	inline constexpr const char* kSoundLabels[] = { "The gems' and the tempering's bells", "The rune hissing hot", "The soul spilling off the line", "A gem turning",
		"A layer cracking", "A layer set: fire", "A layer set: frost", "A layer set: shock", "A layer set: everything else" };

	struct Values
	{
		bool enabled = true;     // off: the enchanter is the game's own, as if we weren't here
		bool ask = true;         // ask Quick or By Hand after each enchantment (off: always by hand)
		bool gemPuzzle = true;   // wake the soul with the three gems first (off: straight to the rune)

		// what it earns: the enchantment's strength at each quality, on top of the game's own (percent)
		float flawed = -10.0f;
		float fine = 10.0f;
		float superb = 20.0f;
		float flawless = 25.0f;
		bool  chargeFromSoul = true;  // a weapon's charge grows with the soul left over (0.9x to 1.2x)

		// play
		float lineWidth = 1.0f;   // how far off the line still counts (> 1 easier)
		float mouseSpeed = 1.0f;
		float stickSpeed = 1.0f;  // the controller's stick moving the wisp
		float uiScale = 0.8f;
		bool  sound = true;
		float master = 0.5f;
		float volume = 0.8f;         // the game's enchanting and magic sounds
		float ambience = 0.8f;       // the soul's hum (its loop)
		float effectsVolume = 0.8f;  // menu clicks, bells, hiss
		static constexpr float kSoundDefault = 0.8f;
		std::map<std::string, float> soundLevels;
		bool hints = true;
		bool tips = true;
		int  padStyle = 0;  // the controller's button names: 0 Xbox, 1 PlayStation
		bool rumble = true;

		// the look
		float glow = 1.0f;   // the rune's bloom
		float dust = 1.0f;   // dust in the candlelight (0 none)
		float zoom = 1.0f;   // > 1 closer
		float tiltDeg = 40.0f;  // (the shared scene's; the enchanter sets its own camera)

		bool logInput = false;
	};

	const Values& Get();
	Values&       Edit();
	void          Load();
	void          Save();
	bool          TipSeen(const char* a_name);
	void          MarkTipSeen(const char* a_name);
	void          ResetTips();
}
