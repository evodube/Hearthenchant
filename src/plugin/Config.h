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
	// Every sound the enchanting makes, each on its own level (1 as it comes, 0 off, 2 twice as loud), on top of the
	// sliders for their kind. The name is the sound's in the bank without its take number (the game's own: g_ and its
	// file's name); the group is where the settings page lists it: 0 the gems, 1 the pour, 2 the tempering, 3 the end,
	// 4 the buttons. The test is what the settings page plays to try it (the bank's name, or the game's file).
	inline constexpr const char* kSoundNames[] = { "gem", "bell", "g_mag_mysticism_soultrap_capture", "g_mag_rune_cast", "loop_soul", "g_ui_enchantrecharge", "spill",
		"g_ui_alchemy_fail", "hiss", "chime", "fire", "frost", "shock", "arcane", "g_mag_enchantment_fire", "g_mag_enchantment_frost", "g_mag_enchantment_shock",
		"g_mag_enchantment_other", "crack", "g_ui_enchanting_itemdestroy", "g_ui_enchanting_itemcreate", "ui_hover", "ui_select", "ui_deny" };
	inline constexpr const char* kSoundLabels[] = { "A gem turning", "A gem's note (higher as more point true)", "The souls joining (all three true)",
		"The rune awakening, and drawn", "The soul's hum", "A stroke finished", "The soul spilling off the line", "The soul running out", "The rune hissing hot",
		"A layer's chime", "A layer set: fire", "A layer set: frost", "A layer set: shock", "A layer set: everything else", "The enchantment taking hold: fire",
		"The enchantment taking hold: frost", "The enchantment taking hold: shock", "The enchantment taking hold: everything else", "A layer cracking",
		"A layer cracking: the game's", "The item made", "A button under the pointer", "A button pressed", "A button that can't be pressed" };
	inline constexpr int kSoundGroup[] = { 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 4, 4, 4 };
	inline constexpr const char* kSoundTest[] = { "gem_0", "bell_0", "sound\\fx\\mag\\mysticism\\soultrap\\mag_mysticism_soultrap_capture.wav",
		"sound\\fx\\mag\\rune\\mag_rune_cast.wav", "sound\\fx\\mag\\mysticism\\soultrap\\mag_mysticism_soultrap_active_lp.wav",
		"sound\\fx\\ui\\enchanting\\ui_enchantrecharge_01.wav", "spill_0", "sound\\fx\\ui\\alchemy\\ui_alchemy_fail_01.wav", "hiss_1", "chime_0", "fire_0",
		"frost_0", "shock_0", "arcane_0", "sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_fire_01.wav",
		"sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_frost_01.wav", "sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_shock_01.wav",
		"sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_other_01.wav", "crack_0", "sound\\fx\\ui\\enchanting\\ui_enchanting_itemdestroy_01.wav",
		"sound\\fx\\ui\\enchanting\\ui_enchanting_itemcreate_01.wav", "ui_hover", "ui_select", "ui_deny" };
	inline constexpr const char* kSoundGroups[] = { "The gems", "The pour", "The tempering", "The end", "Buttons" };
	static_assert(std::size(kSoundNames) == std::size(kSoundLabels) && std::size(kSoundNames) == std::size(kSoundGroup) && std::size(kSoundNames) == std::size(kSoundTest));

	struct Values
	{
		bool enabled = true;     // off: the enchanter is the game's own, as if we weren't here
		bool ask = true;         // ask Quick or By Hand after each enchantment (off: always by hand)
		bool gemPuzzle = true;   // wake the soul with the three gems first (off: straight to the rune)
		bool easyGems = false;   // the easy gem puzzle: each gem turns on its own, and one turn sets it true

		// what it earns: the enchantment's strength at each quality, on top of the game's own (percent)
		float flawed = -10.0f;
		float fine = 10.0f;
		float superb = 20.0f;
		float flawless = 25.0f;
		bool  chargeFromSoul = true;  // a weapon's charge grows with the soul left over (0.9x to 1.2x)
		float xpBonus = 25.0f;        // percent more Enchanting experience for an enchantment finished by hand
		float levelXp = 10.0f;        // character level experience for a Flawless one finished by hand (less by quality)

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
		int   uiStyle = 0;   // the interface's look: 0 Forged (its own), 1 Dear Diary, 2 Skyrim (the game's own), 3 SkyUI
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
