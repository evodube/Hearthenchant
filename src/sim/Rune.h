// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The enchanting's rules, as the preview plays them, in plain C++ with no game code (tests/rune_test.cpp plays it by
// script). Three steps:
//   1. Wake: three soul gems lie round the rune, each turned a third at a time; a turn moves its neighbour too. All
//      three pointing their souls at the rune wakes it.
//   2. Inscribe: the soul's wisp follows the pointer (lagging, wandering more the bigger the soul); held down near the
//      glowing mark it pours along the rune's lines, stroke by stroke. Every point keeps how close it came. The soul
//      drains as it pours, faster dawdling, and spills fast off the line.
//   3. Temper: held, the rune heats; let go inside the band and the layer binds. Three layers. Too hot cracks it.
// Rune space: the rune's middle at 0, its frame's radius about 0.95, x right, y down (the preview's).

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace hn
{
	struct P2
	{
		double x = 0, y = 0;
	};

	// ---------------------------------------------------------------- the glyphs (src/sim/Glyphs.inc)
	struct Line
	{
		std::vector<P2> pts;
		double          weight = 1.0;  // the artist's line weight (1 the sigil's own)
	};
	struct Glyph
	{
		std::string       name;
		int               frame = 0;  // 0 pentagon (weapons), 1 shield (armour), 2 ring (jewellery)
		std::vector<Line> traced;     // [0] the frame
		std::vector<Line> lit;        // small parts that light by themselves as the rune fills
		std::vector<Line> decor;      // the fine ornament (hairlines, bezel, arrowheads)
	};
	int          GlyphCount();
	const char*  GlyphName(int a_i);
	int          GlyphIndex(const std::string& a_name);  // -1 if there's none by that name
	Glyph        LoadGlyph(int a_i);
	// a traced line as it's poured: softly rounded (Catmull-Rom through its points, its sharp turns filleted),
	// resampled every a_step
	std::vector<P2> PourPath(const std::vector<P2>& a_pts, double a_step = 0.045);

	// ---------------------------------------------------------------- the soul gems and the skill
	struct GemInfo
	{
		const char* name;
		double      cap, amp, k, wan, m, charge;
		float       col[3];
	};
	inline constexpr GemInfo kGems[5] = {
		{ "Petty", 0.55, 0.05, 24, 0.012, 0.4, 250, { 0.8f, 0.78f, 0.95f } },
		{ "Lesser", 0.7, 0.08, 21, 0.018, 0.55, 500, { 0.75f, 0.68f, 0.98f } },
		{ "Common", 0.85, 0.1, 18, 0.022, 0.7, 1000, { 0.66f, 0.6f, 1.0f } },
		{ "Greater", 1.0, 0.13, 15, 0.028, 0.85, 2000, { 0.6f, 0.52f, 1.0f } },
		{ "Grand", 1.15, 0.16, 12, 0.035, 1.0, 3000, { 0.56f, 0.45f, 1.0f } },
	};
	inline constexpr const char* kSkills[5] = { "Novice", "Apprentice", "Adept", "Expert", "Master" };
	inline constexpr double      kTol[5] = { 0.156, 0.138, 0.12, 0.108, 0.096 };  // how far off the line still counts
	inline constexpr double      kBandW[5] = { 0.17, 0.15, 0.13, 0.11, 0.09 };    // the tempering band's width
	inline constexpr double      kLo = 0.3, kHi = 2.3, kVMax = 2.6;              // the pour's good pace (rune radii a second)
	inline constexpr int         kLayers = 3;

	struct Quality
	{
		const char* name;
		double      at;     // the overall it takes
		int         bonus;  // the default: Config has the player's
	};
	inline constexpr Quality kQualities[5] = { { "Flawed", 0.0, -10 }, { "Plain", 0.45, 0 }, { "Fine", 0.7, 10 }, { "Superb", 0.85, 20 }, { "Flawless", 0.94, 25 } };

	// ---------------------------------------------------------------- one enchanting at the table
	enum class Phase
	{
		Wake,
		Inscribe,
		Bind,
		Done
	};

	// what happened this step, for the sounds, sparks and words
	struct Event
	{
		enum class Kind
		{
			GemTurned,    // a: the gem, b: how many point true now
			GemExtra,     // a turn past the fewest it needed: soul spent
			GemsSolved,
			Woken,        // the wisp appears
			Engaged,      // the wisp took to the mark
			StrokeDone,   // a: the stroke
			RuneDone,
			SoulOut,
			Spilling,     // (each spark of a spill)
			Poured,       // a tempering layer let go: q, word
			Cracked,
			Bound         // all three layers: q the binding
		};
		Kind        kind;
		int         a = 0, b = 0;
		double      q = 0;
		std::string word;
	};

	struct Point
	{
		P2     p;
		double q = 0;     // how well it was poured (0 not yet)
		double md = 9;    // how close the wisp came
	};
	struct Stroke
	{
		std::vector<Point> pts;
		double             weight = 1.0;
		int                idx = 0;  // how far it's poured
	};

	struct Temper
	{
		int                 layer = 0;
		double              heat = 0, cool = 0, shake = 0;
		bool                hold = false, wasHold = false, armed = false, slam = false;
		double              bands[kLayers][2]{};
		std::vector<double> res;
		std::string         last;
		double              lastAt = -9;
	};

	struct Stats
	{
		double rune = 0, steady = 0, purity = 1, binding = 0, drawn = 1;
		double Overall() const { return 0.45 * rune + 0.15 * steady + 0.15 * purity + 0.15 * binding + 0.10 * drawn; }
	};
	int QualityOf(double a_overall);

	class Run
	{
	public:
		// a_skill 0..4 (Novice..Master), a_gem 0..4 (Petty..Grand), a_lineWidth the settings' (1 as it comes)
		Run(const Glyph& a_glyph, int a_skill, int a_gem, bool a_gems, double a_lineWidth, std::uint32_t a_seed);

		// one step. a_cursor: where the pointer is, in rune space (valid if a_onTable); a_down: held (the mouse's
		// left button, the controller's right trigger, Space)
		void Step(double a_dt, P2 a_cursor, bool a_onTable, bool a_down);
		void TurnGem(int a_i);  // clicked (Wake)
		void EasyGems();        // the easy puzzle: each gem turns on its own, one turn from true (call before any turn)
		bool easyGems = false;
		std::vector<Event> TakeEvents();

		Phase        phase = Phase::Wake;
		double       clock = 0;
		Stats        GetStats() const;
		const Glyph& glyph;
		int          skill, gem;
		double       tol;

		// the gems
		int    turns[3]{}, opt = 0, clicks = 0;
		double disp[3]{}, flare[3]{}, solvedAt = -1;
		bool   Solved() const;
		int    PointingTrue() const;

		// the rune
		std::vector<Stroke> strokes;
		int                 cur = 0;
		double              soul = 1, poured = 0, spilled = 0, drainK = 1;
		double              pourT = 0, offT = 0;  // seconds pouring, and of those off the line (the purity)
		bool                engaged = false, spill = false;
		P2                  wisp{};
		bool                hasWisp = false;
		double              wv = 0;  // the wisp's speed
		double              prec = 0;
		int                 precN = 0;
		std::vector<P2>     trail;
		double              Cover() const;  // how much of the rune is poured (0..1)

		// the binding
		Temper tm;
		double lift = 0;  // the rune lifting off the table to be struck down (0..1)
		double flash = 0, miss = 0;
		double endAt = -1;

	private:
		void StartTemper();
		void Release();
		void Crack();
		void Emit(Event::Kind a_k, int a_a = 0, int a_b = 0, double a_q = 0, std::string a_w = {}) { events.push_back({ a_k, a_a, a_b, a_q, std::move(a_w) }); }

		std::vector<Event> events;
		std::mt19937       rng;
		double             Rnd() { return std::uniform_real_distribution<double>(0.0, 1.0)(rng); }
	};
}
