// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The arcane enchanter: use it as always, pick the item, the enchantment and the soul gem in the game's own menu and
// craft it. Then Hearthenchant asks Quick (the game's own enchantment, as it is) or Enchant by Hand, which takes the
// item to the enchanter, as the preview plays it: turn the three soul gems until their souls point at the rune, pour
// the soul along the enchantment's glyph, then temper the rune into the item in three layers. A Fine, Superb or
// Flawless rune makes the enchantment stronger than the game's; a Flawed one weaker. The game pauses while you work.
namespace Enchant
{
	void OnDataLoaded();
	void OnGameLoaded();
	void Tick(float a_dt);  // every frame while the enchanter is open, from its menu (main thread)
	void Abort();           // something failed: close it (the game's own enchantment is kept)
	void SetupUi(float a_screenH);
	void DrawUi();          // ImGui, inside Present
}
