// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// Plays the enchanting by script: a careful enchanter and a careless one, on every glyph, at Novice and Master.
// g++ -std=c++20 -O2 -o build/rune_test tests/rune_test.cpp src/sim/Rune.cpp && ./build/rune_test
#include "../src/sim/Rune.h"

#include <cmath>
#include <cstdio>
#include <random>

using namespace hn;

namespace
{
	int g_fail = 0;
	void Check(bool a_ok, const char* a_what, const std::string& a_glyph)
	{
		if (!a_ok) {
			std::printf("FAIL %s: %s\n", a_glyph.c_str(), a_what);
			++g_fail;
		}
	}

	struct Result
	{
		double overall = 0;
		int    quality = 0;
		bool   done = false;
		double soul = 0;
	};

	// a_noise: how far the hand wanders off the line (rune units); a_pace: rune radii a second
	Result Play(const Glyph& g, int a_skill, int a_gem, double a_noise, double a_pace, double a_temperAim, std::uint32_t a_seed)
	{
		Run          r(g, a_skill, a_gem, true, 1.0, a_seed);
		std::mt19937 rng(a_seed * 7 + 1);
		std::normal_distribution<double> n(0.0, 1.0);
		const double dt = 1.0 / 60.0;
		// wake: the fewest turns that solve it
		for (int a = 0; a < 3 && r.solvedAt < 0; ++a) {
			for (int b = 0; b < 3; ++b) {
				for (int c = 0; c < 3; ++c) {
					const int k[3] = { a, b, c };
					bool      ok = true;
					for (int i = 0; i < 3; ++i) {
						ok &= (r.turns[i] + k[i] + k[(i + 2) % 3]) % 3 == 0;
					}
					if (ok && a + b + c == r.opt) {
						for (int i = 0; i < 3; ++i) {
							for (int t = 0; t < k[i]; ++t) {
								r.TurnGem(i);
							}
						}
						goto solved;
					}
				}
			}
		}
	solved:
		for (int s = 0; s < 400 && r.phase == Phase::Wake; ++s) {
			r.Step(dt, {}, true, false);
		}
		// inscribe: each stroke from its start, along its points at a pace, the hand wandering
		P2     hand{};
		double off = 0;
		for (int guard = 0; guard < 60 * 300 && r.phase == Phase::Inscribe; ++guard) {
			auto&      st = r.strokes[r.cur];
			const auto target = st.pts[std::min<int>(st.idx + 2, static_cast<int>(st.pts.size()) - 1)].p;
			const bool near = std::hypot(r.wisp.x - st.pts[st.idx].p.x, r.wisp.y - st.pts[st.idx].p.y) < r.tol;
			const bool down = r.engaged || near;
			const double dx = target.x - hand.x, dy = target.y - hand.y, d = std::hypot(dx, dy);
			const double step = (down ? a_pace : 3.0) * dt;
			if (d > 1e-6) {
				hand.x += dx / d * std::min(step, d);
				hand.y += dy / d * std::min(step, d);
			}
			off = off * 0.9 + n(rng) * a_noise * 0.44;  // (wanders about a_noise from the line)
			r.Step(dt, { hand.x + off, hand.y - off }, true, down);
		}
		// temper: hold until the heat is where it aims in the band, let go
		for (int guard = 0; guard < 60 * 60 && r.phase == Phase::Bind; ++guard) {
			bool down = true;
			if (r.lift < 1 || r.tm.cool > 0 || r.tm.slam) {
				down = false;
			} else if (r.tm.layer < kLayers) {
				const double lo = r.tm.bands[r.tm.layer][0], hi = r.tm.bands[r.tm.layer][1];
				down = r.tm.heat < lo + (hi - lo) * a_temperAim;
			}
			r.Step(dt, {}, true, down);
		}
		Result res;
		res.done = r.phase == Phase::Done;
		res.overall = r.GetStats().Overall();
		res.quality = QualityOf(res.overall);
		res.soul = r.soul;
		return res;
	}
}

int main()
{
	Check(GlyphCount() == 46, "46 glyphs", "all");
	int careful[5]{}, careless[5]{};
	for (int i = 0; i < GlyphCount(); ++i) {
		const Glyph g = LoadGlyph(i);
		Check(g.traced.size() >= 2 && g.traced.size() <= 4, "the frame and 1-3 lines traced", g.name);
		Check(!g.decor.empty(), "has its ornament", g.name);
		for (const int skill : { 0, 4 }) {
			const Result good = Play(g, skill, 3, 0.01, 1.0, 0.5, 100 + i);
			const Result bad = Play(g, skill, 3, 0.12, 2.8, 1.6, 200 + i);
			Check(good.done && bad.done, "finishes", g.name);
			Check(good.quality >= 3, "a careful enchanter makes it Superb or better", g.name);
			Check(bad.quality <= 3 && bad.overall < good.overall - 0.08, "a careless one makes it no better than Superb, well below the careful one", g.name);
			Check(good.soul > 0.2, "a careful enchanter has soul to spare (Greater)", g.name);
			++careful[good.quality];
			++careless[bad.quality];
			if (i < 3 || good.quality < 3 || bad.quality > 3) {
				std::printf("%-34s %s  careful %.2f %-8s  careless %.2f %s\n", g.name.c_str(), kSkills[skill], good.overall, kQualities[good.quality].name, bad.overall,
					kQualities[bad.quality].name);
			}
		}
	}
	std::printf("careful:  ");
	for (int q = 0; q < 5; ++q) {
		std::printf("%s %d  ", kQualities[q].name, careful[q]);
	}
	std::printf("\ncareless: ");
	for (int q = 0; q < 5; ++q) {
		std::printf("%s %d  ", kQualities[q].name, careless[q]);
	}
	std::printf("\n%s\n", g_fail ? "FAILED" : "all passed");
	return g_fail ? 1 : 0;
}
