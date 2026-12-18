// The interface styles, shared by the Hearth mods: Forged (the mods' own: smoke-black bands, bone text, ember), Dear Diary
// (near-black pages in thin bronze frames with bracket corners, warm peach text in light condensed type, the chosen thing
// dark red), Skyrim (the game's own: smoke-black bands, white hairlines that fade, off-white type, plain-word buttons) and
// SkyUI (flat near-black panels in a thin grey line, white type, grey labels, the chosen one a light bar). GPL-3.0.
//
// Each drawing helper here answers false for a look the mod draws its own way (its own code then draws as before), true
// when it drew the look's part itself.
#pragma once

#define IMGUI_DEFINE_MATH_OPERATORS
#include <algorithm>
#include <cctype>
#include <cmath>
#include <imgui.h>
#include <string>

namespace UiLook
{
	enum class Look
	{
		Forged,
		Diary,
		Skyrim,
		SkyUI
	};
	struct Palette  // the six colours a mod's interface is written in
	{
		ImU32 ink, dim, ember, ok, bad, legend;
	};
	struct Style
	{
		Look  look = Look::Forged;
		ImU32 soft = IM_COL32(235, 229, 214, 204);    // text a little under the ink (small print)
		ImU32 bright = IM_COL32(255, 255, 255, 255);  // what's picked out in it
		ImU32 info = IM_COL32(143, 195, 255, 255);
		ImU32 rim = IM_COL32(201, 164, 107, 140);  // a frame's edge
		ImU32 rimLo = IM_COL32(201, 164, 107, 51);
		ImU32 mark = IM_COL32(255, 228, 170, 255);  // a target's ring
		ImU32 ring = IM_COL32(255, 255, 255, 255);  // the pointer's
		ImU32 pip = IM_COL32(232, 207, 122, 255);
		ImU32 cursor = IM_COL32(241, 238, 232, 245);
		bool  caps = false;  // buttons and keys in capitals
	};
	inline Style g;

	inline bool Diary() { return g.look == Look::Diary; }
	inline bool SkyUi() { return g.look == Look::SkyUI; }
	inline bool Skyrim() { return g.look == Look::Skyrim; }
	inline bool Forged() { return g.look == Look::Forged; }

	// the look by its setting (0 Forged, 1 Dear Diary, 2 Skyrim, 3 SkyUI): its colours into a_p (a_own: the mod's own, for Forged)
	inline void Apply(int a_style, Palette& a_p, const Palette& a_own)
	{
		g = {};
		a_p = a_own;
		switch (std::clamp(a_style, 0, 3)) {
		case 1:
			g.look = Look::Diary;
			a_p = { IM_COL32(231, 200, 166, 255), IM_COL32(184, 152, 122, 255), IM_COL32(251, 227, 198, 255), IM_COL32(76, 187, 76, 255), IM_COL32(200, 73, 58, 255),
				IM_COL32(217, 165, 78, 255) };
			g.soft = IM_COL32(231, 200, 166, 215), g.bright = IM_COL32(255, 240, 220, 255), g.info = IM_COL32(143, 176, 207, 255);
			g.rim = IM_COL32(138, 100, 70, 255), g.rimLo = IM_COL32(160, 118, 84, 82);
			g.mark = IM_COL32(251, 227, 198, 255), g.ring = IM_COL32(251, 227, 198, 255), g.pip = IM_COL32(184, 40, 28, 255);
			g.cursor = IM_COL32(231, 200, 166, 245), g.caps = true;
			break;
		case 2:
			g.look = Look::Skyrim;
			a_p = { IM_COL32(241, 238, 232, 255), IM_COL32(158, 155, 150, 255), IM_COL32(255, 255, 255, 255), IM_COL32(140, 196, 128, 255), IM_COL32(214, 96, 80, 255),
				IM_COL32(214, 199, 160, 255) };
			g.soft = IM_COL32(220, 217, 210, 210), g.info = IM_COL32(150, 186, 220, 255);
			g.rim = IM_COL32(235, 229, 214, 90), g.rimLo = IM_COL32(235, 229, 214, 30);
			g.mark = IM_COL32(255, 255, 255, 255), g.pip = IM_COL32(241, 238, 232, 255), g.caps = true;
			break;
		case 3:
			g.look = Look::SkyUI;
			a_p = { IM_COL32(236, 236, 236, 255), IM_COL32(150, 150, 150, 255), IM_COL32(255, 255, 255, 255), IM_COL32(118, 196, 96, 255), IM_COL32(214, 82, 72, 255),
				IM_COL32(210, 192, 140, 255) };
			g.soft = IM_COL32(205, 205, 205, 230), g.info = IM_COL32(140, 184, 224, 255);
			g.rim = IM_COL32(255, 255, 255, 64), g.rimLo = IM_COL32(255, 255, 255, 24);
			g.mark = IM_COL32(255, 255, 255, 255), g.pip = IM_COL32(236, 236, 236, 255), g.caps = true;
			break;
		default:
			break;
		}
	}

	inline ImU32 Fade(ImU32 a_c, float a_a)
	{
		const float a = static_cast<float>((a_c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a_a, 0.0f, 1.0f);
		return (a_c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a) << IM_COL32_A_SHIFT);
	}
	inline std::string Caps(std::string a_s)
	{
		if (g.caps) {
			for (auto& c : a_s) {
				c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
			}
		}
		return a_s;
	}

	// Dear Diary's page: near-black, lighter at the top, a thin bronze frame with a black gap and a faint bronze line inside,
	// bronze bracket corners with a dark red dot at each bend, a soft shadow under it (a_s: the mod's pixel scale)
	inline void DiaryPage(ImDrawList* dl, ImVec2 a, ImVec2 b, float a_s, float a_alpha = 1.0f)
	{
		const float line = (std::max)(1.0f, a_s);
		for (int k = 4; k >= 1; --k) {
			dl->AddRectFilled(ImVec2(a.x - 3 * a_s * k, a.y + 2 * a_s * k), ImVec2(b.x + 3 * a_s * k, b.y + 5 * a_s * k), Fade(IM_COL32(0, 0, 0, 40), a_alpha));
		}
		const ImU32 top = Fade(IM_COL32(26, 24, 23, 240), a_alpha), bot = Fade(IM_COL32(8, 8, 8, 240), a_alpha);
		dl->AddRectFilledMultiColor(a, b, top, top, bot, bot);
		dl->AddRect(ImVec2(a.x - line, a.y - line), ImVec2(b.x + line, b.y + line), Fade(IM_COL32(0, 0, 0, 255), a_alpha), 2 * a_s, 0, line);
		dl->AddRect(a, b, Fade(IM_COL32(59, 43, 31, 255), a_alpha), 2 * a_s, 0, line);
		dl->AddRect(ImVec2(a.x + 4 * a_s, a.y + 4 * a_s), ImVec2(b.x - 4 * a_s, b.y - 4 * a_s), Fade(IM_COL32(160, 118, 84, 82), a_alpha), 0.0f, 0, line);
		const float  L = 16 * a_s, i = 7 * a_s, t = (std::max)(1.0f, 1.4f * a_s);
		const ImU32  br = Fade(IM_COL32(154, 114, 80, 255), a_alpha), dot = Fade(IM_COL32(163, 36, 26, 255), a_alpha);
		const ImVec2 cs[4] = { ImVec2(a.x + i, a.y + i), ImVec2(b.x - i, a.y + i), ImVec2(a.x + i, b.y - i), ImVec2(b.x - i, b.y - i) };
		const float  sx[4] = { 1, -1, 1, -1 }, sy[4] = { 1, 1, -1, -1 };
		for (int k = 0; k < 4; ++k) {
			dl->AddLine(cs[k], ImVec2(cs[k].x + L * sx[k], cs[k].y), br, t);
			dl->AddLine(cs[k], ImVec2(cs[k].x, cs[k].y + L * sy[k]), br, t);
			dl->AddCircleFilled(cs[k], 1.8f * a_s, dot);
		}
	}
	// SkyUI's panel: flat near-black, a thin grey line round it, square corners, a faint light line along its top
	inline void FlatPanel(ImDrawList* dl, ImVec2 a, ImVec2 b, float a_s, float a_alpha = 1.0f)
	{
		const float line = (std::max)(1.0f, a_s);
		dl->AddRectFilled(a, b, Fade(IM_COL32(0, 0, 0, 205), a_alpha));
		dl->AddRect(a, b, Fade(g.rim, a_alpha), 0.0f, 0, line);
		dl->AddRectFilled(ImVec2(a.x + line, a.y + line), ImVec2(b.x - line, a.y + line + 2 * a_s), Fade(IM_COL32(255, 255, 255, 14), a_alpha));
	}

	// what a card (a_card) or a strip along the bottom stands on: Dear Diary's framed page, SkyUI's panel (a card) or bottom
	// bar (a strip). Forged and Skyrim: false (the mod's own band)
	inline bool Surface(ImDrawList* dl, ImVec2 a, ImVec2 b, bool a_card, float a_s, float a_alpha = 1.0f)
	{
		const float cx = (a.x + b.x) * 0.5f, full = b.x - a.x;
		if (Diary()) {
			const float w = (std::min)(full, (std::max)(full - 24 * a_s, 0.0f) > 0 ? (std::min)(full - 24 * a_s, a_card ? 900 * a_s : 1060 * a_s) : full);
			DiaryPage(dl, ImVec2(cx - w * 0.5f, a.y), ImVec2(cx + w * 0.5f, a_card ? b.y : b.y - 10 * a_s), a_s, a_alpha);
			return true;
		}
		if (SkyUi()) {
			if (a_card) {
				const float w = (std::min)(full - 24 * a_s, 880 * a_s);
				FlatPanel(dl, ImVec2(cx - w * 0.5f, a.y), ImVec2(cx + w * 0.5f, b.y), a_s, a_alpha);
			} else {
				dl->AddRectFilledMultiColor(a, b, Fade(IM_COL32(0, 0, 0, 150), a_alpha), Fade(IM_COL32(0, 0, 0, 150), a_alpha), Fade(IM_COL32(0, 0, 0, 220), a_alpha),
					Fade(IM_COL32(0, 0, 0, 220), a_alpha));
				dl->AddRectFilled(a, ImVec2(b.x, a.y + (std::max)(1.0f, a_s)), Fade(g.rim, a_alpha));
			}
			return true;
		}
		return false;
	}
	// a box of its own size (a gauge, a panel the mod sizes itself): Dear Diary's page, SkyUI's panel. Forged, Skyrim: false
	inline bool Box(ImDrawList* dl, ImVec2 a, ImVec2 b, float a_s, float a_alpha = 1.0f)
	{
		if (Diary()) {
			DiaryPage(dl, a, b, a_s, a_alpha);
			return true;
		}
		if (SkyUi()) {
			FlatPanel(dl, a, b, a_s, a_alpha);
			return true;
		}
		return false;
	}

	// a button's face; its text colour into a_text. Forged: false
	inline bool ButtonFace(ImDrawList* dl, ImVec2 a, ImVec2 b, bool a_main, bool a_hov, float a_s, ImU32& a_text, ImU32 a_ink, ImU32 a_dim)
	{
		if (Diary()) {
			if (a_main) {
				const ImU32 t = a_hov ? IM_COL32(163, 36, 26, 255) : IM_COL32(138, 28, 18, 255), u = a_hov ? IM_COL32(106, 19, 12, 255) : IM_COL32(86, 15, 10, 255);
				dl->AddRectFilledMultiColor(a, b, t, t, u, u);
				dl->AddRect(a, b, IM_COL32(176, 86, 60, 255), 3 * a_s);
				a_text = IM_COL32(251, 227, 198, 255);
			} else {
				dl->AddRectFilledMultiColor(a, b, IM_COL32(23, 19, 19, 255), IM_COL32(23, 19, 19, 255), IM_COL32(11, 9, 9, 255), IM_COL32(11, 9, 9, 255));
				dl->AddRect(a, b, a_hov ? IM_COL32(196, 148, 106, 255) : IM_COL32(90, 66, 48, 255), 3 * a_s);
				a_text = a_hov ? g.bright : a_ink;
			}
			return true;
		}
		if (SkyUi()) {
			dl->AddRectFilled(a, b, a_hov ? IM_COL32(255, 255, 255, 40) : a_main ? IM_COL32(255, 255, 255, 16) : IM_COL32(0, 0, 0, 160));
			dl->AddRect(a, b, a_hov ? IM_COL32(255, 255, 255, 140) : g.rim);
			a_text = a_hov || a_main ? g.bright : a_ink;
			return true;
		}
		if (Skyrim()) {  // words on the band, the one under the pointer lit with a faint band behind it and a hairline under
			if (a_hov) {
				const ImU32 c0 = IM_COL32(255, 255, 255, 0), c1 = IM_COL32(255, 255, 255, 26), l1 = IM_COL32(235, 229, 214, 128), l0 = IM_COL32(235, 229, 214, 0);
				const float m = (a.x + b.x) * 0.5f, h = (std::max)(1.0f, a_s);
				dl->AddRectFilledMultiColor(a, ImVec2(m, b.y), c0, c1, c1, c0);
				dl->AddRectFilledMultiColor(ImVec2(m, a.y), b, c1, c0, c0, c1);
				dl->AddRectFilledMultiColor(ImVec2(a.x, b.y - h), ImVec2(m, b.y), l0, l1, l1, l0);
				dl->AddRectFilledMultiColor(ImVec2(m, b.y - h), b, l1, l0, l0, l1);
			}
			a_text = a_hov ? g.bright : a_main ? a_ink : a_dim;
			return true;
		}
		return false;
	}
	// a key cap; its text colour into a_text. Forged and Skyrim: false
	inline bool KeyCap(ImDrawList* dl, ImVec2 a, ImVec2 b, float a_s, ImU32& a_text)
	{
		if (Diary()) {
			dl->AddRectFilled(a, b, IM_COL32(5, 5, 5, 170), 5 * a_s);
			dl->AddRect(a, b, g.rim, 5 * a_s);
			a_text = IM_COL32(231, 200, 166, 255);
			return true;
		}
		if (SkyUi()) {
			dl->AddRectFilled(a, b, IM_COL32(52, 52, 52, 235), 3 * a_s);
			dl->AddRect(a, b, IM_COL32(255, 255, 255, 40), 3 * a_s);
			a_text = IM_COL32(255, 255, 255, 255);
			return true;
		}
		return false;
	}
	// the rule under a title. Forged: false
	inline bool Ornament(ImDrawList* dl, float a_cx, float a_y, float a_w, float a_s)
	{
		const float h = (std::max)(1.0f, a_s);
		if (Diary()) {  // a knotted double bronze rule: a dark red diamond in a bronze edge, chevrons and two lines out from it
			const float r = 4.5f * a_s, gap = r + 12 * a_s;
			const ImU32 c1 = g.rim, c0 = Fade(g.rim, 0.0f);
			for (const float d : { -1.5f * a_s, 1.5f * a_s }) {
				dl->AddRectFilledMultiColor(ImVec2(a_cx - a_w * 0.5f, a_y + d), ImVec2(a_cx - gap, a_y + d + h), c0, c1, c1, c0);
				dl->AddRectFilledMultiColor(ImVec2(a_cx + gap, a_y + d), ImVec2(a_cx + a_w * 0.5f, a_y + d + h), c1, c0, c0, c1);
			}
			for (const float sd : { -1.0f, 1.0f }) {
				for (const float o : { 6 * a_s, 11 * a_s }) {
					const float x = a_cx + sd * (r + o);
					dl->AddLine(ImVec2(x + sd * 3 * a_s, a_y - 4 * a_s), ImVec2(x, a_y), c1, h * 1.3f);
					dl->AddLine(ImVec2(x, a_y), ImVec2(x + sd * 3 * a_s, a_y + 4 * a_s), c1, h * 1.3f);
				}
			}
			dl->AddQuadFilled(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(163, 36, 26, 255));
			dl->AddQuad(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(196, 148, 106, 255), h);
			return true;
		}
		if (SkyUi()) {
			dl->AddRectFilled(ImVec2(a_cx - a_w * 0.5f, a_y), ImVec2(a_cx + a_w * 0.5f, a_y + h), IM_COL32(255, 255, 255, 46));
			return true;
		}
		if (Skyrim()) {
			const ImU32 c0 = IM_COL32(235, 229, 214, 0), c1 = IM_COL32(235, 229, 214, 158);
			dl->AddRectFilledMultiColor(ImVec2(a_cx - a_w * 0.5f, a_y), ImVec2(a_cx, a_y + h), c0, c1, c1, c0);
			dl->AddRectFilledMultiColor(ImVec2(a_cx, a_y), ImVec2(a_cx + a_w * 0.5f, a_y + h), c1, c0, c0, c1);
			return true;
		}
		return false;
	}
	// a choice in a row (a grade, a tier): a_hit the one picked; its text colour into a_text. Forged: false
	inline bool Chip(ImDrawList* dl, ImVec2 a, ImVec2 b, bool a_hit, float a_s, float a_alpha, ImU32& a_text, ImU32 a_dim)
	{
		if (Diary()) {
			if (a_hit) {
				const ImU32 t = Fade(IM_COL32(122, 24, 16, 255), a_alpha), u = Fade(IM_COL32(78, 14, 9, 255), a_alpha);
				dl->AddRectFilledMultiColor(a, b, t, t, u, u);
			} else {
				dl->AddRectFilled(a, b, Fade(IM_COL32(5, 5, 5, 200), a_alpha));
			}
			dl->AddRect(a, b, Fade(a_hit ? IM_COL32(160, 64, 44, 255) : IM_COL32(74, 54, 38, 255), a_alpha), 2 * a_s);
		} else if (SkyUi()) {
			if (a_hit) {
				dl->AddRectFilled(a, b, Fade(IM_COL32(255, 255, 255, 46), a_alpha));
			}
		} else if (Skyrim()) {
			if (a_hit) {
				dl->AddRectFilled(a, b, Fade(IM_COL32(255, 255, 255, 22), a_alpha));
			}
			dl->AddRect(a, b, Fade(a_hit ? IM_COL32(255, 255, 255, 200) : IM_COL32(255, 255, 255, 31), a_alpha));
		} else {
			return false;
		}
		a_text = Fade(a_hit ? g.bright : a_dim, a_alpha);
		return true;
	}
	// a bar's track and edge
	inline ImU32 Track(float a_alpha) { return Diary() ? Fade(IM_COL32(5, 5, 5, 230), a_alpha) : Fade(IM_COL32(255, 255, 255, 18), a_alpha); }
	inline ImU32 TrackEdge(float a_alpha)
	{
		return Diary() ? Fade(IM_COL32(74, 54, 38, 255), a_alpha) : Fade(IM_COL32(255, 255, 255, Skyrim() || SkyUi() ? 40 : 31), a_alpha);
	}
	// the names of the looks, for a settings list
	inline const char* kNames[4] = { "Forged", "Dear Diary", "Skyrim", "SkyUI" };
	inline const char* kIni[4] = { "Forged", "DearDiary", "Skyrim", "SkyUI" };
	inline int FromIni(const std::string& a_s)
	{
		std::string s;
		for (const char c : a_s) {
			if (c != ' ') {
				s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
		}
		return s == "deardiary" || s == "diary" ? 1 : s == "skyrim" ? 2 : s == "skyui" ? 3 : s == "forged" ? 0 : -1;
	}
}
