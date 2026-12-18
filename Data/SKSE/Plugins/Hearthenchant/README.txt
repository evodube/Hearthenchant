Hearthenchant - enchant by hand at Skyrim's arcane enchanter (SE, AE and GOG)
======================================================================

Needs: SKSE64, Address Library for SKSE Plugins. Optional: SKSE Menu Framework (in-game settings).
No plugin (.esp) to enable.

Use an arcane enchanter as always: pick the item, the enchantment and the soul gem in the game's own menu and craft it.
Then:
  - Quick: the game's own enchantment, as it is.
  - Enchant by Hand: the item goes to the enchanter and you do it yourself.
      1. Align: turn the three soul gems until all three point their souls at the rune (a turn moves its neighbour).
      2. Inscribe: hold at the glowing mark and pour the soul along the enchantment's glyph, stroke by stroke.
      3. Temper: hold to heat the rune into the item, let go in the band. Three layers; too hot cracks it.
    The Overall sets the strength: Flawed 10% weaker than the game's, Plain the game's own, Fine 10% stronger,
    Superb 20%, Flawless 25%. A weapon's charge grows with the soul left over.

The game pauses while you work at the enchanter; the enchanting, soul trap and rune sounds are the game's own, read
from its archives.

Controls
  Mouse            the wisp (it follows the pointer)       Left button (hold)   pour / heat the rune
  Click a gem      turn it (or 1, 2, 3)                     Space (hold)         pour / heat the rune too
  Right-drag       look round      Wheel   closer or further      C   the view as it was
  M                sound off and on     Enter   confirm      Esc / Tab   abandon (keeps the game's own)

Controller
  Left stick       the pointer and the wisp     RT or A (hold)   pour / heat      LT + stick   look round
  LB / Y / RB      turn the left / back / right gem          D-pad up   the view     Start   confirm     B   abandon
  View             sound off and on. Rumble: Rumble in the INI.

Settings: Data\SKSE\Plugins\Hearthenchant.ini (or SKSE Menu Framework > Hearthenchant).
Hearthenchant.log (My Games\Skyrim Special Edition\SKSE) says what it found on each enchantment.
