// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Rune.h"

#include <algorithm>
#include <cmath>

namespace hn
{
	namespace
	{
#include "Glyphs.inc"

		constexpr double kTurn = 2.0 * 3.14159265358979323846 / 3.0;
		double Clamp(double a_v, double a_lo = 0, double a_hi = 1) { return a_v < a_lo ? a_lo : (a_v > a_hi ? a_hi : a_v); }
		double Dist(P2 a, P2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
		double Wob(double a_t) { return std::sin(a_t * 1.3) + 0.5 * std::sin(a_t * 2.9 + 1.7) + 0.25 * std::sin(a_t * 6.1 + 0.3); }

		double TurnAngle(P2 a, P2 b, P2 c)
		{
			const double ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y;
			const double lu = std::hypot(ux, uy), lv = std::hypot(vx, vy);
			if (lu <= 0 || lv <= 0) {
				return 0;
			}
			return std::acos(Clamp((ux * vx + uy * vy) / (lu * lv), -1, 1)) * 180.0 / 3.14159265358979323846;
		}

		// a glyph's sharp corners rounded a little (a soft fillet), so its light turns them softly
		std::vector<P2> Fillet(const std::vector<P2>& a_p, double a_r = 0.06, double a_corner = 50)
		{
			if (a_p.size() < 3) {
				return a_p;
			}
			std::vector<P2> out{ a_p.front() };
			for (std::size_t i = 1; i + 1 < a_p.size(); ++i) {
				const P2     a = a_p[i - 1], b = a_p[i], c = a_p[i + 1];
				const double ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y, lu = std::hypot(ux, uy), lv = std::hypot(vx, vy);
				if (TurnAngle(a, b, c) < a_corner || lu <= 0 || lv <= 0) {
					out.push_back(b);
					continue;
				}
				const double d = std::min({ a_r, lu * 0.35, lv * 0.35 });
				const P2     p{ b.x - ux / lu * d, b.y - uy / lu * d }, q{ b.x + vx / lv * d, b.y + vy / lv * d };
				for (int k = 0; k <= 10; ++k) {
					const double s = k / 10.0;
					out.push_back({ (1 - s) * (1 - s) * p.x + 2 * (1 - s) * s * b.x + s * s * q.x, (1 - s) * (1 - s) * p.y + 2 * (1 - s) * s * b.y + s * s * q.y });
				}
			}
			out.push_back(a_p.back());
			return out;
		}

		// smoothed through its points (Catmull-Rom), breaking at real corners so those stay crisp
		std::vector<P2> Smooth(const std::vector<P2>& a_p0, double a_corner = 50)
		{
			const auto p = Fillet(a_p0);
			if (p.size() < 3) {
				return p;
			}
			auto ang = [&](std::size_t i) { return TurnAngle(p[i - 1], p[i], p[i + 1]); };
			std::vector<P2> out{ p.front() };
			for (std::size_t i = 0; i + 1 < p.size(); ++i) {
				const P2   p1 = p[i], p2 = p[i + 1];
				const bool s1 = i == 0 || ang(i) > a_corner, s2 = i + 1 == p.size() - 1 || ang(i + 1) > a_corner;
				const P2   p0 = s1 ? P2{ 2 * p1.x - p2.x, 2 * p1.y - p2.y } : p[i - 1];
				const P2   p3 = s2 ? P2{ 2 * p2.x - p1.x, 2 * p2.y - p1.y } : p[i + 2];
				const int  n = std::max(2, static_cast<int>(std::ceil(Dist(p1, p2) / 0.03)));
				for (int k = 1; k <= n; ++k) {
					const double s = static_cast<double>(k) / n, s2v = s * s, s3 = s2v * s;
					auto         cr = [&](double a, double b, double c, double d) {
                        return 0.5 * (2 * b + (-a + c) * s + (2 * a - 5 * b + 4 * c - d) * s2v + (-a + 3 * b - 3 * c + d) * s3);
					};
					out.push_back({ cr(p0.x, p1.x, p2.x, p3.x), cr(p0.y, p1.y, p2.y, p3.y) });
				}
			}
			return out;
		}

		std::vector<P2> Resample(const std::vector<P2>& a_p, double a_step)
		{
			std::vector<P2> out{ a_p.front() };
			double          carry = 0;
			for (std::size_t i = 1; i < a_p.size(); ++i) {
				const P2     a = a_p[i - 1], b = a_p[i];
				const double L = Dist(a, b);
				double       s = a_step - carry;
				while (s <= L) {
					out.push_back({ a.x + (b.x - a.x) * s / L, a.y + (b.y - a.y) * s / L });
					s += a_step;
				}
				carry = L - (s - a_step);
			}
			out.push_back(a_p.back());
			return out;
		}
	}

	int         GlyphCount() { return kGlyphCount; }
	const char* GlyphName(int a_i) { return a_i >= 0 && a_i < kGlyphCount ? kGlyphNames[a_i] : ""; }
	int         GlyphIndex(const std::string& a_name)
	{
		for (int i = 0; i < kGlyphCount; ++i) {
			if (a_name == kGlyphNames[i]) {
				return i;
			}
		}
		return -1;
	}

	Glyph LoadGlyph(int a_i)
	{
		Glyph g;
		if (a_i < 0 || a_i >= kGlyphCount) {
			return g;
		}
		g.name = kGlyphNames[a_i];
		g.frame = g.name.rfind("weapon-", 0) == 0 ? 0 : g.name.rfind("armor-", 0) == 0 ? 1 : 2;
		for (const auto& s : kGlyphStrokes) {
			if (s.glyph != a_i) {
				continue;
			}
			Line l;
			l.weight = s.weight;
			for (int k = 0; k < s.count; ++k) {
				l.pts.push_back({ kGlyphPts[(s.start + k) * 2], kGlyphPts[(s.start + k) * 2 + 1] });
			}
			(s.kind == 0 ? g.traced : s.kind == 1 ? g.lit : g.decor).push_back(std::move(l));
		}
		return g;
	}

	std::vector<P2> PourPath(const std::vector<P2>& a_pts, double a_step)
	{
		if (a_pts.size() < 2) {
			return a_pts;
		}
		return Resample(Smooth(a_pts), a_step);
	}

	int QualityOf(double a_overall)
	{
		int q = 0;
		for (int i = 0; i < 5; ++i) {
			if (a_overall >= kQualities[i].at) {
				q = i;
			}
		}
		return q;
	}

	// ---------------------------------------------------------------- the run
	Run::Run(const Glyph& a_glyph, int a_skill, int a_gem, bool a_gems, double a_lineWidth, std::uint32_t a_seed) :
		glyph(a_glyph), skill(std::clamp(a_skill, 0, 4)), gem(std::clamp(a_gem, 0, 4)), tol(kTol[std::clamp(a_skill, 0, 4)] * a_lineWidth), rng(a_seed)
	{
		std::size_t total = 0;
		for (const auto& l : glyph.traced) {
			Stroke s;
			s.weight = l.weight;
			for (const auto& p : PourPath(l.pts)) {
				s.pts.push_back({ p, 0.0, 9.0 });
			}
			total += s.pts.size();
			strokes.push_back(std::move(s));
		}
		drainK = std::min(1.2, 8.0 / std::max(0.5, total * 0.045));
		// the gems: from solved, three random turns backwards (always solvable in three clicks or fewer)
		if (a_gems) {
			do {
				for (int& t : turns) {
					t = 0;
				}
				for (int k = 0; k < 3; ++k) {
					const int i = static_cast<int>(Rnd() * 3) % 3;
					turns[i] += 2;
					turns[(i + 1) % 3] += 2;
				}
				for (int& t : turns) {
					t %= 3;
				}
			} while (turns[0] == 0 && turns[1] == 0 && turns[2] == 0);
			opt = 9;
			for (int a = 0; a < 3; ++a) {
				for (int b = 0; b < 3; ++b) {
					for (int c = 0; c < 3; ++c) {
						const int k[3] = { a, b, c };
						bool      ok = true;
						for (int i = 0; i < 3; ++i) {
							ok &= (turns[i] + k[i] + k[(i + 2) % 3]) % 3 == 0;
						}
						if (ok) {
							opt = std::min(opt, a + b + c);
						}
					}
				}
			}
			for (int i = 0; i < 3; ++i) {
				disp[i] = turns[i] * kTurn;
			}
		} else {
			phase = Phase::Inscribe;
			hasWisp = true;
			flash = 1;
		}
	}

	void Run::EasyGems()
	{
		if (phase != Phase::Wake || clicks > 0) {
			return;
		}
		easyGems = true;
		opt = 0;
		for (int i = 0; i < 3; ++i) {
			if (turns[i] % 3 != 0) {
				turns[i] = 2;  // a single turn sets it true
				disp[i] = turns[i] * kTurn;
				++opt;
			}
		}
	}

	bool Run::Solved() const { return turns[0] % 3 == 0 && turns[1] % 3 == 0 && turns[2] % 3 == 0; }
	int  Run::PointingTrue() const { return (turns[0] % 3 == 0) + (turns[1] % 3 == 0) + (turns[2] % 3 == 0); }

	void Run::TurnGem(int a_i)
	{
		if (phase != Phase::Wake || solvedAt >= 0 || a_i < 0 || a_i > 2) {
			return;
		}
		++turns[a_i];
		++clicks;
		flare[a_i] = 1;
		if (!easyGems) {
			++turns[(a_i + 1) % 3];
			flare[(a_i + 1) % 3] = 0.6;
		}
		if (clicks > opt) {
			// each turn past the fewest it needed spills 1% of the soul
			const double k = 0.01 * kGems[gem].cap;
			soul -= 0.01;
			spilled += k;
			poured += k;
			Emit(Event::Kind::GemExtra);
		}
		Emit(Event::Kind::GemTurned, a_i, PointingTrue());
	}

	std::vector<Event> Run::TakeEvents()
	{
		std::vector<Event> e;
		e.swap(events);
		return e;
	}

	double Run::Cover() const
	{
		double s = 0;
		int    n = 0;
		for (const auto& st : strokes) {
			for (const auto& p : st.pts) {
				s += p.q;
				++n;
			}
		}
		return n ? s / n : 0.0;
	}

	Stats Run::GetStats() const
	{
		Stats s;
		s.rune = Cover();
		s.steady = precN ? prec / precN : 0.0;
		// by time off the line: a second spilled costs seven of drawing in soul, and counted that way half a soul was lost to
		// a few stumbles and no rune could be Flawless
		s.purity = pourT > 0 ? Clamp(1 - 1.5 * offT / pourT) : 1.0;
		double b = 0;
		for (const double r : tm.res) {
			b += r;
		}
		s.binding = b / kLayers;
		s.drawn = Clamp(1.0 - 0.01 * std::max(0, clicks - opt));  // 1% off for each turn past the fewest it needed (10 turns, 10%)
		return s;
	}

	void Run::StartTemper()
	{
		phase = Phase::Bind;
		tm = Temper{};
		for (int i = 0; i < kLayers; ++i) {
			const double w = kBandW[skill] * (1 - i * 0.08), c = 0.6 + Rnd() * 0.2;
			tm.bands[i][0] = c - w / 2;
			tm.bands[i][1] = c + w / 2;
		}
	}

	void Run::Release()
	{
		if (tm.slam || tm.cool > 0) {
			return;
		}
		const double h = tm.heat, lo = tm.bands[tm.layer][0], hi = tm.bands[tm.layer][1];
		if (h < 0.06) {
			return;  // a tap is not a pour
		}
		double      q;
		std::string word;
		if (h >= lo && h <= hi) {
			q = 1 - std::abs(h - (lo + hi) / 2) / ((hi - lo) / 2) * 0.35;
			word = q > 0.9 ? "True" : "Good";
		} else if (h < lo) {
			q = 0.55 * std::pow(h / lo, 1.5);
			word = "Too soon";
		} else {
			q = 0.45 * (1 - (h - hi) / (1 - hi));
			word = "Too hot";
		}
		tm.res.push_back(q);
		tm.last = word;
		tm.lastAt = clock;
		++tm.layer;
		tm.cool = 0.9;
		flash = std::max(flash, 0.4 + q * 0.8);
		Emit(Event::Kind::Poured, tm.layer, 0, q, word);
	}

	void Run::Crack()
	{
		tm.res.push_back(0);
		tm.last = "Cracked";
		tm.lastAt = clock;
		++tm.layer;
		tm.cool = 1.1;
		tm.shake = 1;
		miss = 1;
		Emit(Event::Kind::Cracked, tm.layer);
	}

	void Run::Step(double a_dt, P2 a_cursor, bool a_onTable, bool a_down)
	{
		const double dt = std::clamp(a_dt, 0.0, 0.1);
		const auto&  G = kGems[gem];
		clock += dt;
		flash = std::max(0.0, flash - dt * 2.2);
		miss = std::max(0.0, miss - dt * 3);
		for (int i = 0; i < 3; ++i) {  // the gems turn smoothly to where they were set
			disp[i] += (turns[i] * kTurn - disp[i]) * (1 - std::exp(-dt * 14));
			flare[i] = std::max(0.0, flare[i] - dt * 2);
		}

		if (phase == Phase::Wake) {
			bool settled = true;
			for (int i = 0; i < 3; ++i) {
				settled &= std::abs(disp[i] - turns[i] * kTurn) < 0.05;
			}
			if (solvedAt < 0 && Solved() && settled) {
				solvedAt = clock;
				Emit(Event::Kind::GemsSolved);
			}
			if (solvedAt >= 0 && clock - solvedAt > 1.1) {
				phase = Phase::Inscribe;
				wisp = {};
				hasWisp = true;
				flash = 1;
				Emit(Event::Kind::Woken);
			}
			return;
		}

		if (phase == Phase::Inscribe) {
			const P2     before = wisp;
			const P2     t{ a_cursor.x + Wob(clock * 2.1) * G.wan * 1.2, a_cursor.y + Wob(clock * 1.7 + 4) * G.wan * 1.2 };
			const double k = 1 - std::exp(-dt * G.k);
			if (a_onTable) {
				wisp.x += (t.x - wisp.x) * k;
				wisp.y += (t.y - wisp.y) * k;
			}
			const double v = Dist(wisp, before) / std::max(dt, 1e-3);
			wv += (v - wv) * std::min(1.0, dt * 10);
			auto& s = strokes[cur];
			auto& pts = s.pts;
			spill = false;
			if (a_down && a_onTable) {
				if (!engaged && Dist(wisp, pts[s.idx].p) < tol * 1.6) {
					engaged = true;
					Emit(Event::Kind::Engaged, cur);
				}
				if (engaged) {
					// at an even pace a whole glyph costs about a sixth of a Greater soul; slow, careful drawing more
					double drain = (0.02 + (wv < kLo ? 0.01 : 0.0)) * dt * drainK;
					double dmin = 9;
					int    far = -1;
					for (int j = s.idx; j < std::min(static_cast<int>(pts.size()), s.idx + 11); ++j) {
						const double d = Dist(wisp, pts[j].p);
						pts[j].md = std::min(pts[j].md, d);
						if (d < dmin) {
							dmin = d;
							if (d < tol) {
								far = j;
							}
						}
					}
					pourT += dt;
					if (dmin > tol * 2.2) {
						spill = true;
						offT += dt;
						const double sp = 0.14 * dt;
						drain += sp;
						spilled += sp;
						Emit(Event::Kind::Spilling);
					} else if (far > s.idx) {
						const double sf = wv > kHi ? std::max(0.35, 1 - (wv - kHi) / kHi * 0.9) : 1.0;
						for (int j = s.idx + 1; j <= far; ++j) {
							// within the inner half of the line's width counts as perfect; it eases off only toward the edge
							const double d = std::min(pts[j].md, tol), e2 = std::max(0.0, d / tol - 0.5) / 0.5, q = (1 - 0.4 * e2 * e2) * sf;
							pts[j].q = std::max(pts[j].q, q);
							prec += 1 - std::max(0.0, d / tol - 0.35) / 0.65;
							++precN;
						}
						if (s.idx == 0) {
							pts[0].q = std::max(pts[0].q, pts.size() > 1 ? pts[1].q : 0.0);
						}
						s.idx = far;
					}
					soul -= drain / G.cap;
					poured += drain;
					if (s.idx >= static_cast<int>(pts.size()) - 1) {
						Emit(Event::Kind::StrokeDone, cur);
						++cur;
						engaged = false;
						if (cur >= static_cast<int>(strokes.size())) {
							cur = static_cast<int>(strokes.size()) - 1;
							Emit(Event::Kind::RuneDone);
							StartTemper();
						}
					}
					if (soul <= 0 && phase == Phase::Inscribe) {
						soul = 0;
						Emit(Event::Kind::SoulOut);
						StartTemper();
					}
				}
			} else {
				engaged = false;
			}
			trail.insert(trail.begin(), wisp);
			if (trail.size() > 22) {
				trail.pop_back();
			}
			return;
		}

		if (phase == Phase::Bind) {
			lift = std::min(1.0, lift + dt / 0.9);
			tm.shake = std::max(0.0, tm.shake - dt * 2.5);
			tm.hold = a_down && lift >= 1 && !tm.slam;
			if (!a_down) {
				tm.armed = true;  // each pour starts with a fresh press
			}
			if (tm.cool > 0) {
				tm.cool -= dt;
				tm.heat = std::max(0.0, tm.heat - dt * 1.4);
				tm.wasHold = false;
			} else if (!tm.slam && tm.layer < kLayers) {
				if (tm.hold && tm.armed) {
					// it heats faster the hotter it gets, and faster each layer
					tm.heat += (0.22 + tm.heat * 0.95) * (1 + tm.layer * 0.16) * dt;
					if (tm.heat >= 1) {
						tm.heat = 1;
						Crack();
						tm.armed = false;
					}
				} else if (!tm.hold && tm.wasHold && tm.heat > 0) {
					Release();
					tm.armed = false;
				} else if (!tm.hold) {
					tm.heat = std::max(0.0, tm.heat - dt * 0.3);
				}
				tm.wasHold = tm.hold && tm.armed;
			}
			if (!tm.slam && tm.layer >= kLayers && tm.cool <= 0) {
				tm.slam = true;
				flash = 1.6;
				double a = 0;
				for (const double r : tm.res) {
					a += r;
				}
				Emit(Event::Kind::Bound, 0, 0, a / kLayers, a / kLayers > 0.9 ? "Tempered true." : a / kLayers > 0.6 ? "Bound." : "Bound, unevenly.");
			}
			if (tm.slam) {
				if (endAt < 0) {
					endAt = clock;
				} else if (clock - endAt > 1.6) {
					phase = Phase::Done;
				}
			}
		}
	}
}
