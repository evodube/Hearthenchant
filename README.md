# Hearthenchant

Enchant by hand at Skyrim's arcane enchanter, in SE, AE and GOG. A sibling of Hearthedging: the same renderer, overlay
and input, and the game's own enchanter, soul gems, items and sounds.

Use an arcane enchanter as always: pick the item, the enchantment and the soul gem in the game's own menu and craft it.
Then choose **Quick** (the game's own enchantment, as it is) or **Enchant by Hand**, which takes the item to the
enchanter in a chamber of its own, lit by its candles:

1. **Align.** Three soul gems float round the rune. Turn them (click, or LB, Y and RB) until all three point their
   souls at the rune; each turn moves its neighbour too. Turns past the fewest it needed spill a little soul.
2. **Inscribe.** The soul's wisp follows the pointer, lagging and wandering more the bigger the soul. Hold at the
   glowing mark and pour it along the enchantment's glyph (the Elder Scrolls Online glyphs, as on UESP), stroke by
   stroke. Too fast runs thin, too slow pools the soul, off the line spills it.
3. **Temper.** Hold to heat the rune into the item and let go in the band. Three layers; too hot cracks it.

The **Overall** grades the rune: Flawed (under 45%) is 10% weaker than the game's, Plain is the game's own, Fine (70%)
10% stronger, Superb (85%) 20%, Flawless (94%) 25%. A weapon's charge grows with the soul left over. All of it is in
`Hearthenchant.ini` and on the settings page.

Controller: the left stick moves the pointer and the wisp, RT (or A) pours and holds, LT with the stick looks round,
B abandons, Start or RB confirms, View mutes.

## Install

SKSE, Address Library for SKSE Plugins, and (for the settings page) SKSE Menu Framework. Install the zip with your
mod manager.

## Building

GitHub Actions builds every push (Windows, MSVC, vcpkg, CommonLibSSE-NG); `Actions > build > Run workflow` publishes
the package to the `dist` branch.

- `src/sim` - the rules, plain C++ (`Rune`: the gems, the pour, the tempering, the grading; `Glyphs.inc`: the 46
  glyphs, made by `tools/make_glyphs.py` from `assets/glyphs/glyphs.json`). `tests/rune_test.cpp` plays it by script.
- `src/plugin` - the SKSE plugin. `Enchant` watches the enchanter, runs the work and its interface; `Scene` and
  `Render3D` draw the game's own enchanter, soul gems and item, the rune's neon light and bloom; `GameSound` reads the
  game's own enchanting sounds from its archives and plays them over the paused game.
- `tools/make_sounds.py` - the bells, hiss and thud, synthesized as the preview makes them.

GPL-3.0 (LICENSE.txt). Barlow Condensed and IM Fell English under the SIL Open Font License.
