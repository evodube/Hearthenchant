// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The game's own sounds, read from its archives by file (the enchanting menu's, the soul trap's, the rune's, the
// enchanted weapons' hum): nothing of Bethesda's ships with Hearthenchant. Played through our own voices, so they sound
// while the game is paused and hushed (as the preview plays them).
namespace GameSound
{
	// sound\fx\... (a .wav or .xwm as the archives have it)
	void Play(const char* a_path, float a_volume, float a_frequency = 1.0f);
	// a loop kept going at a level (0 stops it), its pitch as asked
	void Loop(const char* a_key, const char* a_path, float a_volume, float a_frequency = 1.0f);
	void StopAll();

	inline constexpr const char* kSoulLoop = "sound\\fx\\mag\\mysticism\\soultrap\\mag_mysticism_soultrap_active_lp.wav";
	inline constexpr const char* kCapture = "sound\\fx\\mag\\mysticism\\soultrap\\mag_mysticism_soultrap_capture.wav";
	inline constexpr const char* kCaptureShader = "sound\\fx\\mag\\mysticism\\soultrap\\mag_mysticism_captureshader.wav";
	inline constexpr const char* kRuneCast = "sound\\fx\\mag\\rune\\mag_rune_cast.wav";
	inline constexpr const char* kRuneImpact = "sound\\fx\\mag\\rune\\mag_rune_impact.wav";
	inline constexpr const char* kEnchFire = "sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_fire_01.wav";
	inline constexpr const char* kEnchFrost = "sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_frost_01.wav";
	inline constexpr const char* kEnchShock = "sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_shock_01.wav";
	inline constexpr const char* kEnchOther = "sound\\fx\\mag\\enchantedunsheathe\\mag_enchantment_other_01.wav";
	inline constexpr const char* kItemCreate = "sound\\fx\\ui\\enchanting\\ui_enchanting_itemcreate_01.wav";
	inline constexpr const char* kItemDestroy = "sound\\fx\\ui\\enchanting\\ui_enchanting_itemdestroy_01.wav";
	inline constexpr const char* kLearn = "sound\\fx\\ui\\enchanting\\ui_enchanting_learneffect_01.wav";
	inline constexpr const char* kRecharge1 = "sound\\fx\\ui\\enchanting\\ui_enchantrecharge_01.wav";
	inline constexpr const char* kRecharge2 = "sound\\fx\\ui\\enchanting\\ui_enchantrecharge_02.wav";
	inline constexpr const char* kFail = "sound\\fx\\ui\\alchemy\\ui_alchemy_fail_01.wav";

	void Preload();  // read them all in (main thread), so the first of each isn't a frame late
}
