// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Enchant.h"

#include "Audio.h"
#include "Config.h"
#include "GameSound.h"
#include "Lang.h"
#include "Overlay.h"
#include "Render3D.h"
#include "Scene.h"
#include "SteamOverlay.h"
#include "Ui.h"
#include "UiLook.h"

#include <array>
#include <functional>
#include <map>
#include <random>

#include "../sim/Rune.h"

namespace Enchant
{
	namespace
	{
		using namespace Ui;
		using hb::Quat;
		using hb::Vec3;
		using C3 = std::array<float, 3>;

		constexpr double kPi = 3.14159265358979323846;
		double Clamp(double v, double a = 0.0, double b = 1.0) { return v < a ? a : (v > b ? b : v); }
		double Lerp(double a, double b, double t) { return a + (b - a) * t; }
		C3     Mix(const C3& a, const C3& b, double t)
		{
			return { static_cast<float>(a[0] + (b[0] - a[0]) * t), static_cast<float>(a[1] + (b[1] - a[1]) * t), static_cast<float>(a[2] + (b[2] - a[2]) * t) };
		}
		C3 Mul(const C3& a, double k) { return { static_cast<float>(a[0] * k), static_cast<float>(a[1] * k), static_cast<float>(a[2] * k) }; }
		std::mt19937 g_rng{ 12345 };
		double       Rnd() { return std::uniform_real_distribution<double>(0.0, 1.0)(g_rng); }

		// ---------------------------------------------------------------- the enchantments (the preview's table)
		struct EnchDef
		{
			const char* name;
			const char* suffix;
			const char* glyph;
			C3          col;
			const char* unit;
			int         snd;  // 0 other, 1 fire, 2 frost, 3 shock
			bool        flat = false;
		};
		constexpr C3 kFire{ 1.0f, 0.6f, 0.24f }, kFrost{ 0.66f, 0.86f, 1.0f }, kShock{ 0.72f, 0.78f, 1.0f }, kBlood{ 1.0f, 0.14f, 0.22f }, kMag{ 0.4f, 0.55f, 1.0f },
			kStam{ 0.55f, 0.9f, 0.45f }, kGold{ 1.0f, 0.85f, 0.5f }, kSoul{ 0.65f, 0.5f, 1.0f }, kGreen{ 0.55f, 0.9f, 0.4f }, kViolet{ 0.6f, 0.45f, 1.0f };
		const EnchDef kWeapon[] = {
			{ N_("Fire Damage"), N_("of Burning"), "weapon-flame", kFire, N_("points of fire damage"), 1 },
			{ N_("Frost Damage"), N_("of Chills"), "weapon-frost", kFrost, N_("points of frost damage"), 2 },
			{ N_("Shock Damage"), N_("of Sparks"), "weapon-shock", kShock, N_("points of shock damage"), 3 },
			{ N_("Absorb Health"), N_("of Leeching"), "weapon-absorb_health", kBlood, N_("points of Health absorbed"), 0 },
			{ N_("Absorb Magicka"), N_("of Siphoning"), "weapon-absorb_magicka", kMag, N_("points of Magicka absorbed"), 0 },
			{ N_("Absorb Stamina"), N_("of Gleaning"), "weapon-absorb_stamina", kStam, N_("points of Stamina absorbed"), 0 },
			{ N_("Magicka Damage"), N_("of Sapping"), "weapon-weakening", kMag, N_("points of Magicka damage"), 0 },
			{ N_("Stamina Damage"), N_("of Weariness"), "weapon-crushing", kStam, N_("points of Stamina damage"), 0 },
			{ N_("Fear"), N_("of Dismay"), "weapon-foulness", kViolet, N_("level foes flee"), 0 },
			{ N_("Paralyze"), N_("of Stunning"), "weapon-hardening", { 0.62f, 1.0f, 0.78f }, N_("seconds of paralysis"), 3 },
			{ N_("Soul Trap"), N_("of Souls"), "weapon-prismatic_onslaught", kSoul, N_("seconds of soul trap"), 0 },
			{ N_("Banish"), N_("of Banishing"), "weapon-decrease_health", { 1.0f, 0.75f, 0.45f }, N_("level Daedra banished"), 0 },
			{ N_("Turn Undead"), N_("of Blessing"), "weapon-weapon_damage", { 1.0f, 0.92f, 0.65f }, N_("level undead turned"), 0 },
			{ N_("Chaos Damage"), N_("of Chaos"), "weapon-poison", { 0.95f, 0.55f, 0.85f }, N_("points of chaos damage"), 1 },
		};
		const EnchDef kArmor[] = {
			{ N_("Fortify Health"), N_("of Health"), "armor-health", { 1.0f, 0.54f, 0.42f }, N_("points of Health"), 0 },
			{ N_("Fortify Magicka"), N_("of Magicka"), "armor-magicka", kMag, N_("points of Magicka"), 0 },
			{ N_("Fortify Stamina"), N_("of Stamina"), "armor-stamina", kStam, N_("points of Stamina"), 0 },
			{ N_("Resist Magic"), N_("of Resist Magic"), "armor-prismatic_defense", { 0.85f, 0.75f, 1.0f }, N_("% magic resistance"), 0 },
			{ N_("Resist Fire"), N_("of Fire Resistance"), "jewelry-flame_resist", kFire, N_("% fire resistance"), 1 },
			{ N_("Resist Frost"), N_("of Frost Resistance"), "jewelry-frost_resist", kFrost, N_("% frost resistance"), 2 },
			{ N_("Resist Shock"), N_("of Shock Resistance"), "jewelry-shock_resist", kShock, N_("% shock resistance"), 3 },
			{ N_("Resist Poison"), N_("of Resist Poison"), "jewelry-poison_resist", kGreen, N_("% poison resistance"), 0 },
			{ N_("Resist Disease"), N_("of Resist Disease"), "jewelry-disease_resist", { 0.7f, 0.85f, 0.6f }, N_("% disease resistance"), 0 },
			{ N_("Regenerate Health"), N_("of Remedy"), "jewelry-health_recovery", { 1.0f, 0.5f, 0.45f }, N_("% faster Health regeneration"), 0 },
			{ N_("Regenerate Magicka"), N_("of Recharging"), "jewelry-magicka_recovery", kMag, N_("% faster Magicka regeneration"), 0 },
			{ N_("Regenerate Stamina"), N_("of Recovery"), "jewelry-stamina_recovery", kStam, N_("% faster Stamina regeneration"), 0 },
			{ N_("Fortify Destruction"), N_("of Destruction"), "jewelry-increase_magical_harm", kFire, N_("% cheaper Destruction spells"), 0 },
			{ N_("Fortify One-handed"), N_("of One-Handed"), "jewelry-increase_physical_harm", kGold, N_("% more one-handed damage"), 0 },
			{ N_("Fortify Two-handed"), N_("of Two-Handed"), "jewelry-bashing", kGold, N_("% more two-handed damage"), 0 },
			{ N_("Fortify Block"), N_("of Blocking"), "jewelry-bracing", kGold, N_("% more blocking"), 0 },
			{ N_("Fortify Heavy Armor"), N_("of Heavy Armor"), "jewelry-decrease_physical_harm", { 0.8f, 0.82f, 0.9f }, N_("points of Heavy Armor"), 0 },
			{ N_("Fortify Light Armor"), N_("of Light Armor"), "jewelry-decrease_spell_harm", { 0.8f, 0.9f, 0.8f }, N_("points of Light Armor"), 0 },
			{ N_("Fortify Alchemy"), N_("of Alchemy"), "jewelry-potion_boost", kGreen, N_("% stronger potions"), 0 },
			{ N_("Fortify Restoration"), N_("of Restoration"), "jewelry-potion_speed", { 1.0f, 0.84f, 0.55f }, N_("% cheaper Restoration spells"), 0 },
			{ N_("Fortify Alteration"), N_("of Alteration"), "jewelry-prismatic_recovery", kSoul, N_("% cheaper Alteration spells"), 0 },
			{ N_("Fortify Conjuration"), N_("of Conjuration"), "jewelry-reduce_spell_cost", kViolet, N_("% cheaper Conjuration spells"), 0 },
			{ N_("Fortify Illusion"), N_("of Illusion"), "jewelry-reduce_skill_cost", { 0.8f, 0.6f, 1.0f }, N_("% cheaper Illusion spells"), 0 },
			{ N_("Fortify Carry Weight"), N_("of Strength"), "jewelry-reduce_feat_cost", kGold, N_("points of carry weight"), 0 },
			{ N_("Fortify Archery"), N_("of Archery"), "new-archery", { 0.8f, 0.9f, 0.6f }, N_("% more bow damage"), 0 },
			{ N_("Fortify Sneak"), N_("of Sneaking"), "new-sneak", { 0.6f, 0.6f, 0.95f }, N_("% harder to detect"), 0 },
			{ N_("Fortify Lockpicking"), N_("of Lockpicking"), "new-lockpicking", { 0.9f, 0.85f, 0.7f }, N_("% easier lockpicking"), 0 },
			{ N_("Fortify Pickpocket"), N_("of Deft Hands"), "new-pickpocket", { 0.85f, 0.75f, 0.5f }, N_("% better pickpocketing"), 0 },
			{ N_("Fortify Smithing"), N_("of Smithing"), "new-smithing", { 1.0f, 0.65f, 0.35f }, N_("% better improving"), 1 },
			{ N_("Fortify Barter"), N_("of Haggling"), "new-barter", kGold, N_("% better prices"), 0 },
			{ N_("Muffle"), N_("of Silence"), "new-muffle", { 0.5f, 0.62f, 0.9f }, N_("(you move silently)"), 0, true },
			{ N_("Waterbreathing"), N_("of Waterbreathing"), "new-waterbreathing", { 0.5f, 0.85f, 0.92f }, N_("(you breathe underwater)"), 2, true },
		};
		const char* kVerdicts[5] = { N_("The rune wavers: the enchantment came out weaker than the enchanter's own."), N_("Sound work, as the enchanter would have done it."),
			N_("A clean rune: the enchantment holds stronger."), N_("A true hand: the rune burns steady."), N_("Not a line astray.") };
		constexpr C3 kRed{ 1.0f, 0.32f, 0.22f };

		// what a magic effect is, as one of the table's: by its archetype and the value it works on
		const EnchDef* DefOf(RE::EffectSetting* a_e, bool a_weapon)
		{
			using A = RE::EffectArchetypes::ArchetypeID;
			using V = RE::ActorValue;
			auto W = [](int i) { return &kWeapon[i]; };
			auto R = [](int i) { return &kArmor[i]; };
			if (!a_e) {
				return a_weapon ? W(10) : R(3);
			}
			const auto        arch = a_e->GetArchetype();
			const V           av = a_e->data.primaryAV, res = a_e->data.resistVariable;
			const std::string nm = a_e->GetName() ? a_e->GetName() : "";
			auto              has = [&](const char* s) { return nm.find(s) != std::string::npos; };
			if (a_weapon) {
				switch (arch) {
				case A::kAbsorb: return av == V::kMagicka ? W(4) : av == V::kStamina ? W(5) : W(3);
				case A::kDemoralize: return W(8);
				case A::kParalysis: return W(9);
				case A::kSoulTrap: return W(10);
				case A::kBanish: return W(11);
				case A::kTurnUndead: return W(12);
				default: break;
				}
				if (has("Chaos")) return W(13);
				if (res == V::kResistFire || has("Fire")) return W(0);
				if (res == V::kResistFrost || has("Frost")) return W(1);
				if (res == V::kResistShock || has("Shock")) return W(2);
				if (av == V::kMagicka) return W(6);
				if (av == V::kStamina) return W(7);
				if (has("Fear")) return W(8);
				if (has("Paraly")) return W(9);
				if (has("Banish")) return W(11);
				if (has("Undead")) return W(12);
				return W(10);
			}
			switch (av) {
			case V::kHealth: return R(0);
			case V::kMagicka: return R(1);
			case V::kStamina: return R(2);
			case V::kResistMagic: return R(3);
			case V::kResistFire: return R(4);
			case V::kResistFrost: return R(5);
			case V::kResistShock: return R(6);
			case V::kPoisonResist: return R(7);
			case V::kResistDisease: return R(8);
			case V::kHealRate:
			case V::kHealRateMult: return R(9);
			case V::kMagickaRate:
			case V::kMagickaRateMult: return R(10);
			case V::kStaminaRate:
			case V::kStaminaRateMult: return R(11);
			case V::kDestruction:
			case V::kDestructionModifier:
			case V::kDestructionPowerModifier: return R(12);
			case V::kOneHanded:
			case V::kOneHandedModifier:
			case V::kOneHandedPowerModifier: return R(13);
			case V::kTwoHanded:
			case V::kTwoHandedModifier:
			case V::kTwoHandedPowerModifier: return R(14);
			case V::kBlock:
			case V::kBlockModifier:
			case V::kBlockPowerModifier: return R(15);
			case V::kHeavyArmor:
			case V::kHeavyArmorModifier:
			case V::kHeavyArmorPowerModifier: return R(16);
			case V::kLightArmor:
			case V::kLightArmorModifier:
			case V::kLightArmorPowerModifier: return R(17);
			case V::kAlchemy:
			case V::kAlchemyModifier:
			case V::kAlchemyPowerModifier: return R(18);
			case V::kRestoration:
			case V::kRestorationModifier:
			case V::kRestorationPowerModifier: return R(19);
			case V::kAlteration:
			case V::kAlterationModifier:
			case V::kAlterationPowerModifier: return R(20);
			case V::kConjuration:
			case V::kConjurationModifier:
			case V::kConjurationPowerModifier: return R(21);
			case V::kIllusion:
			case V::kIllusionModifier:
			case V::kIllusionPowerModifier: return R(22);
			case V::kCarryWeight: return R(23);
			case V::kArchery:
			case V::kMarksmanModifier:
			case V::kMarksmanPowerModifier: return R(24);
			case V::kSneak:
			case V::kSneakingModifier:
			case V::kSneakingPowerModifier: return R(25);
			case V::kLockpicking:
			case V::kLockpickingModifier:
			case V::kLockpickingPowerModifier: return R(26);
			case V::kPickpocket:
			case V::kPickpocketModifier:
			case V::kPickpocketPowerModifier: return R(27);
			case V::kSmithing:
			case V::kSmithingModifier:
			case V::kSmithingPowerModifier: return R(28);
			case V::kSpeech:
			case V::kSpeechcraftModifier:
			case V::kSpeechcraftPowerModifier: return R(29);
			case V::kMovementNoiseMult: return R(30);
			case V::kWaterBreathing: return R(31);
			default: break;
			}
			if (has("Muffle")) return R(30);
			if (has("Water")) return R(31);
			return R(3);
		}

		// ---------------------------------------------------------------- the place: the preview's numbers (game units, z up)
		constexpr double kGameTableZ = 64.05;  // the game's enchanter's table top
		double           g_tableZ = kGameTableZ;  // the loaded enchanter's (a replacer's may stand higher)
		const Vec3       kCenter{ 0.0, -28.0, 0.0 };
		const double     kGemAng[3] = { kPi, kPi / 2, 0.0 };  // left, behind, right
		constexpr double kTurn = 2 * kPi / 3;
		const char*      kEnchanterModel = "furniture\\workbenches\\enchantingworkbench01.nif";
		const char*      kGemModels[5] = { "clutter\\soulgem\\soulgempetty01.nif", "clutter\\soulgem\\soulgemlesser01.nif", "clutter\\soulgem\\soulgemcommon01.nif",
				 "clutter\\soulgem\\soulgemgreater01.nif", "clutter\\soulgem\\soulgemgrand01.nif" };
		// the enchanter's candles' flames: where the game puts them, its mesh's AddOnNodes (the candle flame), five a side
		const double kFlames[10][3] = { { -57.54, 10.58, 90.18 }, { -49.11, 16.71, 92.16 }, { -40.0, 23.32, 94.05 }, { -30.98, 29.88, 98.04 }, { -22.49, 36.04, 99.85 },
			{ 22.49, 36.04, 99.85 }, { 30.98, 29.88, 98.04 }, { 40.0, 23.32, 94.05 }, { 49.11, 16.71, 92.16 }, { 57.54, 10.58, 90.18 } };
#include "EnchanterFx.inc"
		// the flames drawn: the loaded enchanter's own candles (its AddOnNodes, a replacer's included), else the game's
		std::vector<Vec3> g_flames;

		struct Lay
		{
			double R = 22, zr = 67, GR = 36, gemZ = 90, dist = 150;
			Vec3   target{ 0, -28, 70 };
			struct Gem
			{
				Vec3   p;
				double toC = 0;
			} gems[3];
		};
		Lay  g_lay;
		Vec3 ToW(const hn::P2& u, double z) { return { kCenter.x + u.x * g_lay.R, kCenter.y - u.y * g_lay.R, z }; }
		Vec3 ToW(double ux, double uy, double z) { return ToW(hn::P2{ ux, uy }, z); }
		hn::P2 ToU(const Vec3& w) { return { (w.x - kCenter.x) / g_lay.R, -(w.y - kCenter.y) / g_lay.R }; }

		// ---------------------------------------------------------------- state
		std::mutex g_mtx;
		enum class Phase
		{
			Idle,
			Loading,  // the meshes coming in (their sizes for the layout)
			Ask,      // Quick or Enchant by Hand
			Working,
			Result
		};
		Phase  g_phase = Phase::Idle;
		double g_clock = 0.0, g_phaseAt = 0.0, g_loadT = 0.0;

		// the enchantment the game just made
		struct Job
		{
			RE::TESBoundObject*  obj = nullptr;
			RE::ExtraDataList*   xl = nullptr;
			RE::EnchantmentItem* ench = nullptr;
			std::uint16_t        charge = 0;
			std::string          name, model;
			bool                 weapon = true;
			int                  jewel = 0;  // 1 a ring, 2 an amulet
			bool                 shield = false;
			bool                 body = false;  // a cuirass, robe or outfit
			bool                 feet = false;
			int                  gem = 3, skill = 2;
			const EnchDef*       def = &kWeapon[0];
			double               base = 0.0;  // its first effect's strength (magnitude, or duration if it has none)
			bool                 byDuration = false;
		};
		Job g_job;

		bool                                                                    g_inCrafting = false, g_atBench = false;
		std::map<std::pair<RE::TESBoundObject*, RE::ExtraDataList*>, RE::EnchantmentItem*> g_snap;
		std::map<RE::TESBoundObject*, std::pair<int, int>>                       g_gemSnap;  // count, soul level
		double                                                                  g_lastPoll = 0.0;

		// the run
		std::unique_ptr<hn::Glyph> g_glyph;
		std::unique_ptr<hn::Run>   g_run;
		int                        g_hover = -1;
		double                     g_zShown = 0, g_spillT = 0, g_hissT = 0;
		struct Wave
		{
			double t, q;
		};
		std::vector<Wave> g_waves;
		std::string       g_msg;
		double            g_msgT = 0;
		void              Flash(std::string a_m, double a_t = 1.6)
		{
			g_msg = std::move(a_m);
			g_msgT = a_t;
		}
		bool   g_confirm = false;
		bool   g_lmb = false;
		double g_mx = 0, g_my = 0;  // the pointer (pixels)
		bool   g_onTable = false;
		hn::P2 g_mu{};
		bool   g_applied = false;

		// the result
		struct Card
		{
			int         qi = 1;
			double      ov = 0, left = 1;
			hn::Stats   s;
		};
		Card g_card;

		// the view: right-drag to look, the wheel to come closer
		struct View
		{
			double yaw = 0, pitch = 0, zoom = 1;
			bool   drag = false;
			double lx = 0, ly = 0;
		} g_view;
		struct Cam
		{
			Vec3   target{ 0, -4, 84 };
			double dist = 235, yaw = 0, pitch = 0.3;
			Vec3   eye, fwd, right, up;
		} g_cam;

		// the props
		struct Props
		{
			Scene::Id bench = -1, item = -1, gems[3]{ -1, -1, -1 };
			bool      itemFit = false, gemFit = false, benchFit = false;
			bool      wicksFit = false, topFit = false;
			int       topTries = 0;
			Vec3      benchShift{};
			Vec3      itemLo, itemHi, gemLo, gemHi;
			double    itemScale = 1, itemRot = 0;
		} P;
		std::vector<Render3D::Item> g_room;

		// sparks
		struct Part
		{
			Vec3   p, v;
			double g = 0, life = 1, max = 1;
			C3     c;
			double s = 0.2;
		};
		std::vector<Part> g_parts;
		void Burst(const Vec3& p, const C3& col, int n, double sp = 30, double life = 0.9, double grav = 0)
		{
			for (int i = 0; i < n; ++i) {
				const double a = Rnd() * 6.283, el = (Rnd() - 0.3) * 1.2, v = sp * (0.3 + Rnd());
				g_parts.push_back({ p, { std::cos(a) * std::cos(el) * v, std::sin(a) * std::cos(el) * v, std::sin(el) * v + sp * 0.3 }, grav, life * (0.6 + Rnd() * 0.6), life, col, 0.18 + Rnd() * 0.25 });
			}
		}

		// the sounds: the game's own, and our bells, hiss and thuds
		struct Later
		{
			double      at;
			std::string name;
			float       vol, pitch;
		};
		std::vector<Later> g_later;
		// a bell at a note: the gems' ("bell_0") or a tempering layer's ("chime_0": the same bell, its own level)
		void Bell(double a_f, double a_vol, double a_delay = 0.0, const char* a_name = "bell_0")
		{
			if (a_delay > 0) {
				g_later.push_back({ g_clock + a_delay, a_name, static_cast<float>(a_vol * 2.0), static_cast<float>(a_f / 440.0) });
				return;
			}
			Audio::Play({ a_name, static_cast<float>(a_vol * 2.0), static_cast<float>(a_f / 440.0) });
		}
		const double kScale[9] = { 293.66, 349.23, 392, 440, 523.25, 587.33, 698.46, 783.99, 880 };
		void         Rumble(float a_s, float a_w, float a_ms)
		{
			if (Config::Get().rumble) {
				Overlay::Rumble(a_s, a_w, a_ms);
			}
		}

		// ---------------------------------------------------------------- the game's enchanter
		enum class Act
		{
			ByHand,
			Quick,
			Abandon,
			AbandonYes,
			AbandonNo,
			Done
		};
		std::vector<Act> g_acts;
		std::mutex       g_actMtx;
		void             Post(Act a_a)
		{
			std::lock_guard lk(g_actMtx);
			g_acts.push_back(a_a);
		}

		RE::GPtr<RE::CraftingMenu> Crafting()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu<RE::CraftingMenu>() : RE::GPtr<RE::CraftingMenu>();
		}
		void ShowCrafting(bool a_show)
		{
			if (auto m = Crafting(); m && m->uiMovie) {
				m->uiMovie->SetVisible(a_show);
			}
		}
		bool AtEnchanter()
		{
			auto  m = Crafting();
			auto* sub = m ? m->GetCraftingSubMenu() : nullptr;
			auto* f = sub ? sub->furniture : nullptr;
			using B = RE::TESFurniture::WorkBenchData::BenchType;
			return f && (f->workBenchData.benchType.get() == B::kEnchanting || f->workBenchData.benchType.get() == B::kEnchantingExperiment);
		}

		template <class F>
		void EachItemList(F a_f)
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			auto* inv = pc ? pc->GetInventoryChanges() : nullptr;
			if (!inv || !inv->entryList) {
				return;
			}
			for (auto* e : *inv->entryList) {
				if (!e || !e->object || !(e->object->IsWeapon() || e->object->IsArmor()) || !e->extraLists) {
					continue;
				}
				for (auto* xl : *e->extraLists) {
					if (xl) {
						a_f(e->object, xl);
					}
				}
			}
		}
		RE::EnchantmentItem* EnchOf(RE::ExtraDataList* a_xl)
		{
			auto* x = a_xl ? a_xl->GetByType<RE::ExtraEnchantment>() : nullptr;
			return x ? x->enchantment : nullptr;
		}

		void Snapshot()
		{
			g_snap.clear();
			EachItemList([](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) { g_snap[{ a_o, a_xl }] = EnchOf(a_xl); });
			g_gemSnap.clear();
			if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
				for (auto& [obj, data] : pc->GetInventory([](RE::TESBoundObject& a_o) { return a_o.IsSoulGem(); })) {
					g_gemSnap[obj] = { data.first, data.second ? static_cast<int>(data.second->GetSoulLevel()) : 0 };
				}
			}
		}

		// the soul gem the game just used: the one there's one fewer of
		int GemUsed()
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) {
				return -1;
			}
			std::map<RE::TESBoundObject*, int> now;
			for (auto& [obj, data] : pc->GetInventory([](RE::TESBoundObject& a_o) { return a_o.IsSoulGem(); })) {
				now[obj] = data.first;
			}
			for (const auto& [obj, was] : g_gemSnap) {
				const auto it = now.find(obj);
				const int  n = it != now.end() ? it->second : 0;
				if (n < was.first) {
					int lv = was.second;
					if (lv <= 0) {
						if (auto* sg = obj->As<RE::TESSoulGem>()) {
							lv = static_cast<int>(sg->GetContainedSoul());
						}
					}
					if (lv > 0) {
						return std::clamp(lv - 1, 0, 4);
					}
				}
			}
			return -1;
		}

		int SkillTier()
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			const float v = pc ? pc->AsActorValueOwner()->GetActorValue(RE::ActorValue::kEnchanting) : 50.0f;
			return v >= 100 ? 4 : v >= 75 ? 3 : v >= 50 ? 2 : v >= 25 ? 1 : 0;
		}

		void OpenWork();

		void Poll()
		{
			std::lock_guard lk(g_mtx);
			if (!g_atBench || g_phase != Phase::Idle || !Config::Get().enabled) {
				return;
			}
			Job  found;
			bool hit = false;
			EachItemList([&](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) {
				auto* e = EnchOf(a_xl);
				if (hit || !e) {
					return;
				}
				const auto it = g_snap.find({ a_o, a_xl });
				if (it == g_snap.end() || it->second != e) {
					hit = true;
					found.obj = a_o;
					found.xl = a_xl;
					found.ench = e;
					found.charge = a_xl->GetByType<RE::ExtraEnchantment>()->charge;
				}
			});
			if (!hit) {
				return;
			}
			const int gem = GemUsed();
			Snapshot();
			found.weapon = found.obj->IsWeapon();
			if (const char* dn = found.xl->GetDisplayName(found.obj)) {
				found.name = dn;
			}
			if (found.name.empty() && found.obj->GetName()) {
				found.name = found.obj->GetName();
			}
			if (auto* w = found.obj->As<RE::TESObjectWEAP>()) {
				found.model = w->GetModel() ? w->GetModel() : "";
			} else if (auto* a = found.obj->As<RE::TESObjectARMO>()) {
				const char* m = a->worldModels[0].GetModel();
				if (!m || !*m) {
					m = a->worldModels[1].GetModel();
				}
				found.model = m ? m : "";
				using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
				found.jewel = a->HasPartOf(Slot::kRing) ? 1 : a->HasPartOf(Slot::kAmulet) ? 2 : 0;
				found.shield = a->HasPartOf(Slot::kShield);
				found.body = a->HasPartOf(Slot::kBody);
				found.feet = a->HasPartOf(Slot::kFeet);
			}
			spdlog::info("  {:08X} {}: model '{}'{}", found.obj->GetFormID(), found.weapon ? "weapon" : "armour", found.model,
				found.jewel == 1 ? " (a ring)" : found.jewel == 2 ? " (an amulet)" : "");
			found.skill = SkillTier();
			found.gem = gem >= 0 ? gem : 3;
			RE::Effect* first = !found.ench->effects.empty() ? found.ench->effects[0] : nullptr;
			found.def = DefOf(first ? first->baseEffect : nullptr, found.weapon);
			if (first) {
				found.base = first->effectItem.magnitude;
				if (found.base <= 0.0) {
					found.base = first->effectItem.duration;
					found.byDuration = true;
				}
			}
			spdlog::info("The enchanter made {} ({}): {} {:.1f}, a {} soul (gem {}found), {} Enchanting", found.name, found.weapon ? "weapon" : "armour", found.def->name, found.base,
				hn::kGems[found.gem].name, gem >= 0 ? "" : "not ", hn::kSkills[found.skill]);
			if (hn::GlyphIndex(found.def->glyph) < 0) {
				spdlog::warn("  no glyph named {}: the game's own is kept", found.def->glyph);
				return;
			}
			g_job = found;
			OpenWork();
		}

		// The game's own "item made" chime plays the moment the enchanter makes the item, before the work at the table
		// begins. While you're at the enchanter it's hushed (its sound forms turned all the way down); Hearthenchant plays
		// it at the end instead, as the preview does. Put back as it was when the menu closes.
		std::vector<std::pair<RE::BGSStandardSoundDef*, std::uint16_t>> g_muted;
		void MuteCreate(bool a_mute)
		{
			if (!a_mute) {
				for (auto& [d, att] : g_muted) {
					d->soundCharacteristics.staticAttenuation = att;
				}
				g_muted.clear();
				return;
			}
			if (!g_muted.empty()) {
				return;
			}
			std::vector<RE::BSResource::ID> ids;
			for (const auto& pre : { std::string(), std::string("data\\") }) {
				RE::BSResource::ID id;
				id.GenerateFromPath((pre + "sound\\fx\\ui\\enchanting\\ui_enchanting_itemcreate_01.wav").c_str());
				ids.push_back(id);
			}
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh) {
				return;
			}
			for (auto* form : dh->GetFormArray<RE::BGSSoundDescriptorForm>()) {
				auto* def = form ? skyrim_cast<RE::BGSStandardSoundDef*>(form->soundDescriptor) : nullptr;
				if (!def) {
					continue;
				}
				for (const auto& sf : def->soundFiles) {
					bool hit = false;
					for (const auto& id : ids) {
						hit |= sf.file == id.file && sf.dir == id.dir && std::memcmp(sf.ext, id.ext, 4) == 0;
					}
					if (hit) {
						g_muted.emplace_back(def, def->soundCharacteristics.staticAttenuation);
						def->soundCharacteristics.staticAttenuation = 10000;  // -100 dB
						break;
					}
				}
			}
			spdlog::info("The enchanter's chime: {} sound form(s) hushed while at the enchanter", g_muted.size());
		}

		// While a crafting menu is open: once it's the enchanter's, a few times a second on the main thread, look for the
		// item it just enchanted. A little thread of our own asks for each look.
		std::atomic<bool> g_watcher{ false }, g_lookQueued{ false };
		void PollStep()
		{
			g_lookQueued = false;
			if (!g_inCrafting) {
				return;
			}
			if (!g_atBench) {
				if (AtEnchanter()) {
					std::lock_guard lk(g_mtx);
					Snapshot();
					g_atBench = true;
					MuteCreate(true);
					spdlog::info("At the enchanter: {} items and {} kinds of soul gem watched", g_snap.size(), g_gemSnap.size());
					// (and anything in the pack with no name: what the enchanter lists as <Missing Name>)
					if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
						if (auto* inv = pc->GetInventoryChanges(); inv && inv->entryList) {
							for (auto* e : *inv->entryList) {
								const char* nm = e && e->object ? e->object->GetName() : nullptr;
								if (e && (!e->object || !nm || !*nm)) {
									spdlog::info("  an entry with no name: form {:08X}, type {}, count {}, {} extra list(s)", e->object ? e->object->GetFormID() : 0u,
										e->object ? static_cast<int>(e->object->GetFormType()) : -1, e->countDelta, e->extraLists ? std::distance(e->extraLists->begin(), e->extraLists->end()) : 0);
								}
							}
						}
					}
					for (const auto& [obj, cs] : g_gemSnap) {
						spdlog::info("  {} x{}, soul level {} (0 empty, 1 petty .. 5 grand)", obj && obj->GetName() ? obj->GetName() : "?", cs.first, cs.second);
					}
				}
			} else {
				const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
				if (now - g_lastPoll > 0.1) {
					g_lastPoll = now;
					Poll();
				}
			}
		}
		void StartWatcher()
		{
			if (g_watcher.exchange(true)) {
				return;
			}
			std::thread([] {
				while (g_inCrafting) {
					std::this_thread::sleep_for(std::chrono::milliseconds(120));
					if (g_inCrafting && !g_lookQueued.exchange(true)) {
						if (auto* t = SKSE::GetTaskInterface()) {
							t->AddTask([] { PollStep(); });
						} else {
							g_lookQueued = false;
						}
					}
				}
				g_watcher = false;
			}).detach();
		}
		class MenuWatch final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_e && std::string_view(a_e->menuName.c_str()) == RE::CraftingMenu::MENU_NAME) {
					if (a_e->opening) {
						g_inCrafting = true;
						g_atBench = false;
						StartWatcher();
					} else {
						g_inCrafting = false;
						g_atBench = false;
						SKSE::GetTaskInterface()->AddTask([] { MuteCreate(false); });
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		// ---------------------------------------------------------------- the room: a round chamber of Nordic ridged stone
		struct Mesh
		{
			std::vector<std::uint8_t>  v;
			std::vector<std::uint16_t> i;
			int                        base() const { return static_cast<int>(v.size() / Render3D::kOwnStride); }
			static std::uint16_t       Half(float f)
			{
				std::uint32_t x;
				std::memcpy(&x, &f, 4);
				const std::uint32_t s = (x >> 16) & 0x8000;
				const int           e = static_cast<int>((x >> 23) & 0xFF) - 127 + 15;
				const std::uint32_t m = x & 0x7FFFFF;
				if (e <= 0) {
					return static_cast<std::uint16_t>(s);
				}
				if (e >= 31) {
					return static_cast<std::uint16_t>(s | 0x7BFF);
				}
				return static_cast<std::uint16_t>(s | (e << 10) | (((m + 0x1000) >> 13) & 0x3FF));
			}
			void Vert(const Vec3& p, const Vec3& n0, const Vec3& t0, double u, double vv)
			{
				const Vec3   n = n0.Normalized(), t = t0.Normalized(), b = n.Cross(t);
				const float  pos[4] = { static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), static_cast<float>(b.x) };
				auto         enc = [](double x) { return static_cast<std::uint8_t>(std::clamp((x * 0.5 + 0.5) * 255.0 + 0.5, 0.0, 255.0)); };
				const std::uint16_t uv[2] = { Half(static_cast<float>(u)), Half(static_cast<float>(vv)) };
				const std::size_t   o = v.size();
				v.resize(o + Render3D::kOwnStride);
				std::memcpy(v.data() + o, pos, 16);
				std::memcpy(v.data() + o + 16, uv, 4);
				const std::uint8_t nn[4] = { enc(n.x), enc(n.y), enc(n.z), enc(b.y) }, tt[4] = { enc(t.x), enc(t.y), enc(t.z), enc(b.z) };
				std::memcpy(v.data() + o + 20, nn, 4);
				std::memcpy(v.data() + o + 24, tt, 4);
			}
			void Tri(int a, int b, int c)
			{
				i.push_back(static_cast<std::uint16_t>(a));
				i.push_back(static_cast<std::uint16_t>(b));
				i.push_back(static_cast<std::uint16_t>(c));
			}
		};
		Render3D::Item RoomItem(Mesh&& a_m, std::uint64_t a_key, ID3D11ShaderResourceView* a_d, ID3D11ShaderResourceView* a_n, double a_k)
		{
			Render3D::Item it;
			it.desc = Render3D::kOwnDesc;
			it.vertexCount = static_cast<std::uint32_t>(a_m.v.size() / Render3D::kOwnStride);
			it.indexCount = static_cast<std::uint32_t>(a_m.i.size());
			it.dynVerts = std::make_shared<const std::vector<std::uint8_t>>(std::move(a_m.v));
			it.dynIdx = std::make_shared<const std::vector<std::uint16_t>>(std::move(a_m.i));
			it.dynKey = 0xE7C0000000ull + a_key;
			it.diffuse = a_d;
			it.normal = a_n;
			it.tint[0] = static_cast<float>(a_k), it.tint[1] = static_cast<float>(a_k * 0.95), it.tint[2] = static_cast<float>(a_k * 0.9);
			it.rot[0] = it.rot[4] = it.rot[8] = 1.0f;
			it.scale = 1.0f;
			it.specScale = 0.35f;
			it.gloss = 20.0f;
			it.shadow = false;
			it.name = "room";
			return it;
		}
		void MakeRoom()
		{
			if (!g_room.empty()) {
				return;
			}
			auto* wallD = Scene::Texture("textures\\dungeons\\ridgedstonewall01.dds");
			auto* wallN = Scene::Texture("textures\\dungeons\\ridgedstonewall01_n.dds");
			auto* flrD = Scene::Texture("textures\\dungeons\\ridgedstonefloor01.dds");
			auto* flrN = Scene::Texture("textures\\dungeons\\ridgedstonefloor01_n.dds");
			if (!wallD || !flrD) {
				return;  // (not loaded yet: again next frame)
			}
			const double RAD = 360, HT = 380, CX = 0, CY = 40, TW = 150, TF = 110;
			const int    SEG = 64, ROWS = 6;
			{
				Mesh m;
				for (int s = 0; s <= SEG; ++s) {
					for (int r = 0; r <= ROWS; ++r) {
						const double a = s * 2 * kPi / SEG, z = static_cast<double>(r) / ROWS * HT;
						m.Vert({ CX + std::cos(a) * RAD, CY + std::sin(a) * RAD, z }, { -std::cos(a), -std::sin(a), 0 }, { -std::sin(a), std::cos(a), 0 },
							static_cast<double>(s) / SEG * 2 * kPi * RAD / TW, 1 - z / TW);
					}
				}
				for (int s = 0; s < SEG; ++s) {
					for (int r = 0; r < ROWS; ++r) {
						const int a = s * (ROWS + 1) + r, b = a + ROWS + 1;
						m.Tri(a, b, b + 1);
						m.Tri(a, b + 1, a + 1);
					}
				}
				g_room.push_back(RoomItem(std::move(m), 1, wallD, wallN, 2.4));
			}
			auto disc = [&](double z, double up, double T, std::uint64_t key, ID3D11ShaderResourceView* d, ID3D11ShaderResourceView* n, double k) {
				Mesh      m;
				const int RN = 10;
				m.Vert({ CX, CY, z }, { 0, 0, up }, { 1, 0, 0 }, CX / T, CY / T);
				for (int r = 1; r <= RN; ++r) {
					for (int s = 0; s < SEG; ++s) {
						const double a = s * 2 * kPi / SEG, rr = RAD * r / RN, x = CX + std::cos(a) * rr, y = CY + std::sin(a) * rr;
						m.Vert({ x, y, z }, { 0, 0, up }, { 1, 0, 0 }, x / T, y / T);
					}
				}
				for (int s = 0; s < SEG; ++s) {
					m.Tri(0, 1 + s, 1 + (s + 1) % SEG);
				}
				for (int r = 1; r < RN; ++r) {
					for (int s = 0; s < SEG; ++s) {
						const int a = 1 + (r - 1) * SEG + s, b = 1 + (r - 1) * SEG + (s + 1) % SEG;
						m.Tri(a, a + SEG, b + SEG);
						m.Tri(a, b + SEG, b);
					}
				}
				g_room.push_back(RoomItem(std::move(m), key, d, n, k));
			};
			disc(0, 1, TF, 2, flrD, flrN, 0.8);
			disc(HT, -1, TW, 3, wallD, wallN, 0.9);
		}

		// ---------------------------------------------------------------- the layout (the preview's place())
		void Layout()
		{
			const double R = g_job.weapon ? 22.0 : g_job.jewel == 1 ? 8.0 : g_job.jewel == 2 ? 12.0 : 0.0;
			double       thick = 2;
			double       Rr = R;
			if (P.itemFit) {
				// laid flat: its thinnest side down (a weapon's own mesh may stand on its edge), then its long side across,
				// as the preview's sword lies
				const Vec3   lo = P.itemLo, hi = P.itemHi;
				const double ex = hi.x - lo.x, ey = hi.y - lo.y, ez = hi.z - lo.z;
				Quat         q0{};
				// only weapons and boots are turned flat (boots lie on their side): other armor's and jewelry's ground models
				// already rest as they fall, and turning those by their thinnest side laid a helmet on its back
				if (!g_job.weapon && !g_job.feet) {
				} else if (ex < ey && ex < ez) {
					q0 = Quat::FromAxisAngle({ 0, 1, 0 }, kPi / 2);
				} else if (ey < ex && ey < ez) {
					q0 = Quat::FromAxisAngle({ 1, 0, 0 }, kPi / 2);
				}
				if (g_job.shield) {
					q0 = Quat::FromAxisAngle({ 1, 0, 0 }, kPi) * q0;  // (a shield's ground model lies face down: turned face up)
				}
				auto box = [&](const Quat& q, Vec3& bl, Vec3& bh) {
					if (Scene::TurnedBounds(P.item, q, bl, bh)) {
						return;  // from its vertices: it lies on the table, not a box's corner below it
					}
					bl = { 1e9, 1e9, 1e9 }, bh = { -1e9, -1e9, -1e9 };
					for (int c = 0; c < 8; ++c) {
						const Vec3 w = q.Rotate({ (c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z });
						bl = { std::min(bl.x, w.x), std::min(bl.y, w.y), std::min(bl.z, w.z) };
						bh = { std::max(bh.x, w.x), std::max(bh.y, w.y), std::max(bh.z, w.z) };
					}
				};
				Vec3 bl, bh;
				box(q0, bl, bh);
				P.itemRot = bh.y - bl.y > bh.x - bl.x ? -kPi / 2 : 0.0;
				if (g_job.body) {
					P.itemRot += kPi;  // (a cuirass or outfit lay with its neck toward you: turned the right way up)
				} else if (g_job.jewel == 2) {
					P.itemRot -= kPi / 2;  // an amulet lies as it hangs: the chain away, the pendant toward you
				}
				const Quat q = Quat::FromAxisAngle({ 0, 0, 1 }, P.itemRot) * q0;
				box(q, bl, bh);
				P.itemScale = std::min(1.0, 110.0 / std::max({ bh.x - bl.x, bh.y - bl.y, 1.0 }));
				thick = (bh.z - bl.z) * P.itemScale;  // its measured height: the rune lies just over its top
				if (Rr <= 0) {
					Rr = Clamp(0.35 * std::max(bh.x - bl.x, bh.y - bl.y) * P.itemScale, 10, 24);
				}
				Vec3 pos{ kCenter.x - (bl.x + bh.x) / 2 * P.itemScale, kCenter.y - (bl.y + bh.y) / 2 * P.itemScale, g_tableZ - bl.z * P.itemScale };
				Scene::Place(P.item, pos, q, static_cast<float>(P.itemScale));
				Scene::Hide(P.item, false);
				spdlog::info("{} measures ({:.1f}, {:.1f}, {:.1f}) .. ({:.1f}, {:.1f}, {:.1f}): laid flat at scale {:.2f}, {:.1f} thick", g_job.name, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z,
					P.itemScale, (bh.z - bl.z) * P.itemScale);
			}
			if (Rr <= 0) {
				Rr = 16;
			}
			g_lay.R = Rr;
			g_lay.zr = g_tableZ + thick + 1.2;  // (just clear of the item's highest point, so the rune never cuts into it)
			g_lay.GR = std::max(Rr * 1.55, 36.0);
			g_lay.gemZ = g_tableZ + 7;  // just over the table, close to the bench
			for (int i = 0; i < 3; ++i) {
				const double r = g_lay.GR * (i == 1 ? 0.62 : 1.0);
				g_lay.gems[i].p = { kCenter.x + std::cos(kGemAng[i]) * r, kCenter.y + std::sin(kGemAng[i]) * r, g_lay.gemZ };
				g_lay.gems[i].toC = std::atan2(kCenter.y - g_lay.gems[i].p.y, kCenter.x - g_lay.gems[i].p.x);
			}
			g_lay.target = { kCenter.x, kCenter.y - 3, g_lay.zr + 8 };
			g_lay.dist = (g_lay.GR + 24) * 2.45;
		}

		double GemLen() { return P.gemFit ? P.gemHi.z - P.gemLo.z : 18.0; }
		double GemScale() { return std::min(1.0, 19.0 / std::max(1.0, GemLen())); }
		double GemHalf() { return GemLen() / 2 * GemScale(); }
		Vec3   GemTip(int i)
		{
			const auto&  g = g_lay.gems[i];
			const double h = g.toC + (g_run ? g_run->disp[i] : 0.0);
			return { g.p.x + std::cos(h) * GemHalf(), g.p.y + std::sin(h) * GemHalf(), g.p.z + std::sin(g_clock * 1.3 + i * 2) * 0.8 };
		}
		// a soul gem lying on its side, its tip turned to a heading, slowly spinning on its long axis
		void PlaceGem(int i, double heading, double bob, double spin, double k)
		{
			if (P.gems[i] < 0 || !P.gemFit) {
				return;
			}
			const Vec3   c{ (P.gemLo.x + P.gemHi.x) / 2, (P.gemLo.y + P.gemHi.y) / 2, (P.gemLo.z + P.gemHi.z) / 2 };
			const double s = GemScale() * std::max(k, 0.001);
			const Quat   q = Quat::FromAxisAngle({ 0, 0, 1 }, heading) * Quat::FromAxisAngle({ 0, 1, 0 }, kPi / 2) * Quat::FromAxisAngle({ 0, 0, 1 }, spin);
			const Vec3   gp{ g_lay.gems[i].p.x, g_lay.gems[i].p.y, g_lay.gems[i].p.z + bob };
			Scene::Place(P.gems[i], gp - q.Rotate(c * s), q, static_cast<float>(s));
		}

		void BuildScene()
		{
			P = {};
			g_tableZ = kGameTableZ;
			P.bench = Scene::Add(kEnchanterModel);
			if (P.bench >= 0) {
				Scene::Place(P.bench, {}, Quat{}, 1.0f);
				Scene::Hide(P.bench, true);  // (till it's measured and set where the preview has it)
			}
			if (!g_job.model.empty()) {
				P.item = Scene::Add(g_job.model);
				if (P.item >= 0) {
					Scene::HideShapes(P.item, { "scb", "scabbard", "edgeblood", "\\blood\\", "sheath", "swordholder" });
					Scene::Unhide(P.item);  // (the game's own copy of the item's mesh is culled: every part of ours came hidden)
					// shown from the start, on the table under the rune (as Hearthedging shows its weapon while it's measured:
					// hidden till then, it never came back), and laid flat once it's measured
					Scene::Place(P.item, { kCenter.x, kCenter.y, g_tableZ + 1 }, Quat{}, 1.0f);
				} else {
					spdlog::warn("{}: its mesh {} didn't load", g_job.name, g_job.model);
				}
			}
			for (int i = 0; i < 3; ++i) {
				P.gems[i] = Scene::Add(kGemModels[g_job.gem]);
				if (P.gems[i] >= 0) {
					Scene::Hide(P.gems[i], true);
				}
			}
			spdlog::info("Scene: enchanter {} ({}), item {} ({}), gems {} {} {} ({})", P.bench, kEnchanterModel, P.item, g_job.model.empty() ? "no model" : g_job.model, P.gems[0],
				P.gems[1], P.gems[2], kGemModels[g_job.gem]);
		}

		// ---------------------------------------------------------------- opening, closing
		void CloseWork()
		{
			Audio::StopAll();
			GameSound::StopAll();
			Scene::Close();
			g_phase = Phase::Idle;
			g_run.reset();
			g_glyph.reset();
			g_parts.clear();
			g_waves.clear();
			g_later.clear();
			g_confirm = false;
			g_room.clear();
			P = {};
			ShowCrafting(true);
		}

		void OpenWork()
		{
			if (Scene::IsOpen()) {
				return;
			}
			if (Overlay::Broken()) {
				spdlog::info("Drawing the enchanter crashed earlier: the game's own until the game's restarted");
				return;
			}
			ShowCrafting(false);
			Scene::Open();
			BuildScene();
			g_clock = 0.0;
			g_phase = Phase::Loading;
			g_loadT = 0.0;
			g_applied = false;
			g_msg.clear();
			g_msgT = 0;
			g_view = {};
			g_cam = {};
			g_glyph = std::make_unique<hn::Glyph>(hn::LoadGlyph(hn::GlyphIndex(g_job.def->glyph)));
			Audio::Ready();
			GameSound::Preload();
			Layout();
		}

		void StartRun()
		{
			const auto& cfg = Config::Get();
			g_run = std::make_unique<hn::Run>(*g_glyph, g_job.skill, g_job.gem, cfg.gemPuzzle, cfg.lineWidth, static_cast<std::uint32_t>(std::random_device{}()));
			if (cfg.gemPuzzle && cfg.easyGems) {
				g_run->EasyGems();
			}
			g_phase = Phase::Working;
			g_phaseAt = g_clock;
			g_zShown = 0;
			g_waves.clear();
			g_parts.clear();
			GameSound::Play(GameSound::kRuneCast, 0.35f);
			if (cfg.gemPuzzle) {
				Flash(Tr("Turn the gems until all three point their souls at the rune."), 3);
			} else {
				Flash(Tr("The souls are one. Bring the wisp to the glowing mark."), 2.6);
			}
			spdlog::info("Enchanting {} by hand: {} ({}), a {} soul, {}", g_job.name, g_job.def->name, g_job.def->glyph, hn::kGems[g_job.gem].name, hn::kSkills[g_job.skill]);
		}

		// what it's worth: the game's own, the quality's share stronger (or weaker)
		int Bonus(int a_qi)
		{
			const auto& c = Config::Get();
			switch (a_qi) {
			case 0: return static_cast<int>(std::round(c.flawed));
			case 2: return static_cast<int>(std::round(c.fine));
			case 3: return static_cast<int>(std::round(c.superb));
			case 4: return static_cast<int>(std::round(c.flawless));
			default: return 0;
			}
		}
		std::pair<int, int> Values(int a_qi)
		{
			const int v0 = std::max(1, static_cast<int>(std::round(g_job.base)));
			const int m = Bonus(a_qi);
			int       v1 = std::max(1, static_cast<int>(std::round(g_job.base * (1 + m / 100.0))));
			if (m && v1 == v0) {
				v1 = std::max(1, v0 + (m > 0 ? 1 : -1));  // a bonus or a loss always shows
			}
			return { v0, v1 };
		}
		int Charge1()
		{
			if (!g_job.weapon) {
				return 0;
			}
			return Config::Get().chargeFromSoul ? static_cast<int>(std::round(g_job.charge * (0.9 + 0.3 * g_card.left))) : g_job.charge;
		}

		void Finish()
		{
			const auto s = g_run->GetStats();
			g_card.s = s;
			g_card.ov = s.Overall();
			g_card.qi = hn::QualityOf(g_card.ov);
			g_card.left = g_run->soul;
			g_phase = Phase::Result;
			g_phaseAt = g_clock;
			GameSound::Play(GameSound::kItemCreate, 0.7f);
			Rumble(0.4f, 0.6f, 300);
			spdlog::info("{}: overall {:.0f}% ({}): rune {:.2f} steady {:.2f} purity {:.2f} tempered {:.2f} gems {:.2f}, soul left {:.2f}", g_job.name, g_card.ov * 100,
				hn::kQualities[g_card.qi].name, s.rune, s.steady, s.purity, s.binding, s.drawn, g_card.left);
		}

		// the experience for finishing by hand: a share more Enchanting on top of the game's own (it counts one use of
		// the skill for each item enchanted: the same, scaled), and character level experience by how well it went
		void AwardXp()
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) {
				return;
			}
			const auto& c = Config::Get();
			if (const float use = c.xpBonus / 100.0f; use > 0.0f) {
				pc->AddSkillExperience(RE::ActorValue::kEnchanting, use);
				spdlog::info("Enchanting experience: {:.0f}% more of an enchantment's", c.xpBonus);
			}
			const float points = c.levelXp * static_cast<float>(std::clamp(g_card.qi, 0, 4)) / 4.0f;
			auto*       skills = pc->GetInfoRuntimeData().skills;
			if (points <= 0.0f || !skills || !skills->data) {
				return;
			}
			auto&      d = *skills->data;
			const bool could = d.xp >= d.levelThreshold;
			d.xp += points;
			spdlog::info("Level experience: +{:.1f} ({:.0f} of {:.0f})", points, d.xp, d.levelThreshold);
			if (!could && d.xp >= d.levelThreshold) {
				RE::SendHUDMessage::ShowHUDMessage(Tr("You can level up.").c_str());
			}
		}

		// the enchantment made again at its new strength (a created enchantment may be shared: a new one, not that one
		// changed), and the weapon's charge
		void Apply()
		{
			if (g_applied) {
				return;
			}
			g_applied = true;
			bool found = false;
			EachItemList([&](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) { found |= a_o == g_job.obj && a_xl == g_job.xl && EnchOf(a_xl) == g_job.ench; });
			if (!found) {
				spdlog::warn("{} is no longer in the pack as it was: nothing changed", g_job.name);
				return;
			}
			auto* xe = g_job.xl->GetByType<RE::ExtraEnchantment>();
			const auto [v0, v1] = Values(g_card.qi);
			const double k = g_job.def->flat || v0 <= 0 ? 1.0 : static_cast<double>(v1) / v0;
			const int    ch = Charge1();
			if (std::abs(k - 1.0) > 1e-4) {
				RE::BSTArray<RE::Effect> effs;
				effs.resize(g_job.ench->effects.size());
				for (std::uint32_t i = 0; i < g_job.ench->effects.size(); ++i) {
					const auto* e = g_job.ench->effects[i];
					auto&       n = effs[i];
					n.effectItem = e->effectItem;
					n.baseEffect = e->baseEffect;
					n.cost = e->cost;
					if (n.effectItem.magnitude > 0.0f) {
						n.effectItem.magnitude = static_cast<float>(std::max(1.0, std::round(n.effectItem.magnitude * k * 100.0) / 100.0));
					} else if (n.effectItem.duration > 0) {
						n.effectItem.duration = static_cast<std::uint32_t>(std::max(1.0, std::round(n.effectItem.duration * k)));
					}
				}
				auto* mgr = RE::BGSCreatedObjectManager::GetSingleton();
				RE::EnchantmentItem* made = mgr ? (g_job.weapon ? mgr->AddWeaponEnchantment(effs) : mgr->AddArmorEnchantment(effs)) : nullptr;
				if (made) {
					xe->enchantment = made;
					g_job.ench = made;
				} else {
					spdlog::warn("{}: the game didn't make the new enchantment: its own is kept", g_job.name);
				}
			}
			if (g_job.weapon && ch > 0) {
				xe->charge = static_cast<std::uint16_t>(std::clamp(ch, 1, 65535));
				if (auto* c = g_job.xl->GetByType<RE::ExtraCharge>()) {
					c->charge = static_cast<float>(xe->charge);
				}
			}
			Snapshot();
			AwardXp();
			spdlog::info("{}: {} -> {} ({}){}", g_job.name, v0, v1, hn::kQualities[g_card.qi].name, g_job.weapon ? fmt::format(", charge {} -> {}", g_job.charge, ch) : "");
		}

		// ---------------------------------------------------------------- the effects batch (the preview's buildDyn)
		std::vector<Render3D::FxVert> g_fxb[2];  // 0 light added, 1 the rune's strokes (brightest taken)
		int                           g_fxCur = 0;
		void Vtx(const Vec3& p, double u, double v, double m, const C3& c, double a)
		{
			auto& b = g_fxb[g_fxCur];
			if (b.size() > 6 * 90000) {
				return;
			}
			Render3D::FxVert x;
			x.p[0] = static_cast<float>(p.x), x.p[1] = static_cast<float>(p.y), x.p[2] = static_cast<float>(p.z);
			x.u = static_cast<float>(u), x.v = static_cast<float>(v), x.m = static_cast<float>(m);
			x.c[0] = c[0], x.c[1] = c[1], x.c[2] = c[2], x.c[3] = static_cast<float>(a);
			b.push_back(x);
		}
		void Quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, double m, const C3& col, double a0, double a1, double u0 = 0, double u1 = 1)
		{
			Vtx(a, u0, 0, m, col, a0);
			Vtx(b, u1, 0, m, col, a1);
			Vtx(c, u1, 1, m, col, a1);
			Vtx(a, u0, 0, m, col, a0);
			Vtx(c, u1, 1, m, col, a1);
			Vtx(d, u0, 1, m, col, a0);
		}
		// (camera-facing glows are drawn a little toward the eye, by their size: a flat card through a gem or the table
		// was cut off where it went into it, a hard edge across the soft glow)
		Vec3 Toward(const Vec3& p, double s) { return p - g_cam.fwd * std::min(s, std::max(0.0, (p - g_cam.eye).Length() - 4.0)); }
		void Sprite(const Vec3& p0, double s, const C3& col, double a)
		{
			const Vec3 p = Toward(p0, s);
			const Vec3 r = g_cam.right * s, u = g_cam.up * s;
			const Vec3 A = p - r - u, B = p + r - u, C = p + r + u, D = p - r + u;
			Vtx(A, 0, 0, 0, col, a), Vtx(B, 1, 0, 0, col, a), Vtx(C, 1, 1, 0, col, a), Vtx(A, 0, 0, 0, col, a), Vtx(C, 1, 1, 0, col, a), Vtx(D, 0, 1, 0, col, a);
		}
		void FlatGlow(const Vec3& p, double s, const C3& col, double a)
		{
			const Vec3 A{ p.x - s, p.y - s, p.z }, B{ p.x + s, p.y - s, p.z }, C{ p.x + s, p.y + s, p.z }, D{ p.x - s, p.y + s, p.z };
			Vtx(A, 0, 0, 0, col, a), Vtx(B, 1, 0, 0, col, a), Vtx(C, 1, 1, 0, col, a), Vtx(A, 0, 0, 0, col, a), Vtx(C, 1, 1, 0, col, a), Vtx(D, 0, 1, 0, col, a);
		}
		void Upright(const Vec3& p, double w, double h, const C3& col, double a, double mode, const double* uv)
		{
			const Vec3   r = Vec3{ g_cam.right.x, g_cam.right.y, 0 }.Normalized(), R = r * w, U{ 0, 0, h };
			const double u0 = uv[0], v0 = uv[1], u1 = uv[2], v1 = uv[3];
			const Vec3   A = p - R, B = p + R, C = B + U, D = A + U;
			Vtx(A, u0, v1, mode, col, a), Vtx(B, u1, v1, mode, col, a), Vtx(C, u1, v0, mode, col, a);
			Vtx(A, u0, v1, mode, col, a), Vtx(C, u1, v0, mode, col, a), Vtx(D, u0, v0, mode, col, a);
		}
		void SpriteT(const Vec3& p0, double w, double h, const C3& col, double a, double mode)
		{
			const Vec3 p = Toward(p0, std::max(w, h));
			const Vec3 r = g_cam.right * w, u = g_cam.up * h;
			const Vec3 A = p - r - u, B = p + r - u, C = p + r + u, D = p - r + u;
			Vtx(A, 0, 1, mode, col, a), Vtx(B, 1, 1, mode, col, a), Vtx(C, 1, 0, mode, col, a), Vtx(A, 0, 1, mode, col, a), Vtx(C, 1, 0, mode, col, a), Vtx(D, 0, 0, mode, col, a);
		}
		// a camera-facing ribbon through points; u runs along its length
		void Ribbon(const std::vector<Vec3>& P, const std::function<double(int)>& W, const C3& col, const std::function<double(int)>& A, double mode = 1, double uk = 0.05)
		{
			const int n = static_cast<int>(P.size());
			if (n < 2) {
				return;
			}
			double zlo = 1e9, zhi = -1e9;
			for (const auto& p : P) {
				zlo = std::min(zlo, p.z), zhi = std::max(zhi, p.z);
			}
			const bool flatOn = zhi - zlo < 0.6;
			auto       side = [&](int i) {
                const Vec3 t = (P[std::min(n - 1, i + 1)] - P[std::max(0, i - 1)]).Normalized();
                if (flatOn) {
                    const Vec3 a = P[std::max(0, i - 1)], b = P[i], c = P[std::min(n - 1, i + 1)];
                    const Vec3 t1 = i > 0 ? (b - a).Normalized() : (c - b).Normalized(), t2 = i < n - 1 ? (c - b).Normalized() : t1;
                    const Vec3 tm = (t1 + t2).Normalized();
                    const double ch = std::max(0.72, tm.Dot(t1));
                    return tm.Cross({ 0, 0, 1 }).Normalized() * (W(i) / ch);
                }
                const Vec3 vd = (P[i] - g_cam.eye).Normalized();
                return t.Cross(vd).Normalized() * W(i);
			};
			Vec3   s0 = side(0);
			double L = 0;
			for (int i = 0; i < n - 1; ++i) {
				const Vec3   s1 = side(i + 1);
				const double d = (P[i + 1] - P[i]).Length() * uk;
				Quad(P[i] - s0, P[i + 1] - s1, P[i + 1] + s1, P[i] + s0, mode, col, A(i), A(i + 1), L, L + d);
				s0 = s1;
				L += d;
			}
		}
		void Ribbon(const std::vector<Vec3>& P, double w, const C3& col, double a, double mode = 1, double uk = 0.05)
		{
			Ribbon(P, [w](int) { return w; }, col, [a](int) { return a; }, mode, uk);
		}
		// a neon line: each segment a capsule lit by its distance from the line, taking the brightest where they overlap
		void Neon(const std::vector<Vec3>& P, const std::function<double(int)>& r, const C3& col, const std::function<double(int)>& a, bool taper = false)
		{
			const int n = static_cast<int>(P.size());
			if (n < 2) {
				return;
			}
			auto R = [&](int i) { return r(i) * (taper ? std::min(1.0, 0.6 + 0.4 * std::min(i, n - 1 - i) / 4.0) : 1.0); };
			const int prev = g_fxCur;
			g_fxCur = 1;
			for (int i = 0; i < n - 1; ++i) {
				const Vec3   p = P[i], q = P[i + 1], d = q - p;
				const double len = d.Length();
				if (len < 1e-4) {
					continue;
				}
				const double rr = (R(i) + R(i + 1)) / 2;
				const Vec3   dir = d * (1 / len), nm = dir.Cross({ 0, 0, 1 }).Normalized();
				const double L = len / rr, m = 10 + L;
				const Vec3   ex = dir * rr, ey = nm * rr;
				const Vec3   A0 = p - ex - ey, B0 = q + ex - ey, C0 = q + ex + ey, D0 = p - ex + ey;
				const double a0 = a(i), a1 = a(i + 1);
				Vtx(A0, -1, -1, m, col, a0), Vtx(B0, L + 1, -1, m, col, a1), Vtx(C0, L + 1, 1, m, col, a1);
				Vtx(A0, -1, -1, m, col, a0), Vtx(C0, L + 1, 1, m, col, a1), Vtx(D0, -1, 1, m, col, a0);
			}
			g_fxCur = prev;
		}
		void Neon(const std::vector<Vec3>& P, double r, const C3& col, double a, bool taper = false)
		{
			Neon(P, [r](int) { return r; }, col, [a](int) { return a; }, taper);
		}
		std::vector<Vec3> RingPts(const hn::P2& c, double r, double z, int n = 72, double a0 = 0, double a1 = 6.2832)
		{
			std::vector<Vec3> P;
			for (int k = 0; k <= n; ++k) {
				const double t = a0 + (a1 - a0) * k / n;
				P.push_back(ToW(c.x + std::cos(t) * r, c.y + std::sin(t) * r, z));
			}
			return P;
		}

		double Flick(int i)
		{
			const double c = g_clock;
			return 0.8 + 0.1 * std::sin(c * (7.3 + i * 1.7) + i * 2) * std::sin(c * 3.1 + i * 0.7) + 0.07 * std::sin(c * 17 + i * 3) + 0.03 * std::sin(c * 31 + i);
		}
		// the game's candle flame, as its particles play it: a few flame frames rising and shrinking, and the glow
		void Candle(const Vec3& p, int i)
		{
			static const double kFrames[4][4] = { { 0, 0, 0.5, 0.5 }, { 0.5, 0, 1, 0.5 }, { 0, 0.5, 0.5, 1 }, { 0.5, 0.5, 1, 1 } };
			const double f = Flick(i), sway = std::sin(g_clock * 2.3 + i) * 0.08 + std::sin(g_clock * 6.1 + i * 2) * 0.04;
			for (int k = 0; k < 3; ++k) {
				const double t = std::fmod(g_clock * 2.2 + i * 0.37 + k / 3.0, 1.0);
				const auto&  fr = kFrames[static_cast<int>(std::floor(g_clock * 9 + i + k * 2)) % 4];
				const double w = 1.05 * (1 - t * 0.45) * f, h = 4.2 * (1 - t * 0.35) * f;
				Upright({ p.x + sway * t * 2, p.y, p.z + 0.1 + t * 0.9 }, w, h, { 1, 0.95f, 0.85f }, 0.75 * (1 - t * 0.7), 3, fr);
			}
			// (no glow round the flame: just the flame)
		}
		struct Dust
		{
			double x, y, z, s, r;
		};
		std::vector<Dust> g_dust;
		void DrawDust()
		{
			if (g_dust.empty()) {
				std::mt19937 rr(9);
				std::uniform_real_distribution<double> U(0, 1);
				for (int i = 0; i < 110; ++i) {
					g_dust.push_back({ (U(rr) - 0.5) * 260, -90 + U(rr) * 170, 30 + U(rr) * 170, U(rr) * 6.28, 0.25 + U(rr) * 0.4 });
				}
			}
			const double k = Config::Get().dust;
			if (k <= 0.01) {
				return;
			}
			for (const auto& d : g_dust) {
				const Vec3   p{ d.x + std::sin(g_clock * 0.13 + d.s) * 8, d.y + std::cos(g_clock * 0.11 + d.s * 1.3) * 8, d.z + std::sin(g_clock * 0.07 + d.s * 2) * 10 };
				const double nearK = std::max(0.0, 1 - std::min((p - Vec3{ -46, 24, 104 }).Length(), (p - Vec3{ 46, 24, 104 }).Length()) / 140);
				if (nearK > 0.05) {
					Sprite(p, d.r, { 1, 0.8f, 0.55f }, nearK * nearK * 0.45 * (0.6 + 0.4 * std::sin(g_clock * 1.7 + d.s)) * k);
				}
			}
		}

		const C3& ECol() { return g_job.def->col; }
		const C3  GCol() { return { hn::kGems[g_job.gem].col[0], hn::kGems[g_job.gem].col[1], hn::kGems[g_job.gem].col[2] }; }
		double    ItemTop() { return g_lay.zr - 0.8; }
		double    RuneZ()
		{
			auto& r = *g_run;
			if (r.phase != hn::Phase::Bind && r.phase != hn::Phase::Done) {
				return g_lay.zr;
			}
			const auto&  tm = r.tm;
			const double done = std::min(tm.layer, hn::kLayers) / static_cast<double>(hn::kLayers), top = g_lay.zr + g_lay.R * 0.32, low = ItemTop() + 0.3;
			const double target = tm.slam ? low : top + (g_lay.zr + 0.5 - top) * done - tm.heat * g_lay.R * 0.04;
			const double lifted = g_lay.zr + (target - g_lay.zr) * (tm.slam ? 1 : (1 - std::cos(r.lift * kPi)) / 2);
			g_zShown = g_zShown != 0 ? g_zShown + (lifted - g_zShown) * 0.2 : lifted;
			return g_zShown;
		}
		// a beam's strength along it: easing in from the gem's tip, out well before the rune's heart
		double BeamFade(double t)
		{
			const double in = Clamp(t / 0.12), out = Clamp((1 - t) / 0.3);
			return in * in * (3 - 2 * in) * out * out * (3 - 2 * out);
		}
		bool GemOk(int i) { return g_run->turns[i] % 3 == 0 && std::abs(g_run->disp[i] - g_run->turns[i] * kTurn) < 0.3; }

		void BuildFx()
		{
			g_fxb[0].clear();
			g_fxb[1].clear();
			g_fxCur = 0;
			if (g_flames.empty()) {
				for (const auto& f : kFlames) {
					g_flames.push_back({ f[0], f[1], f[2] });
				}
			}
			for (int i = 0; i < static_cast<int>(g_flames.size()); ++i) {
				Candle({ g_flames[i].x, g_flames[i].y, g_flames[i].z - 0.5 }, i);  // (a touch under the node: down onto the wick)
			}
			// the enchanter's orb: its green swirl as the game's effect shader plays it (scrolling), and the soft glow over it
			{
				const C3     oc{ kOrbColor[0], kOrbColor[1], kOrbColor[2] };
				const double su = g_clock * 0.05, sv = g_clock * 0.11;
				for (int k = 0; k < kOrbVerts; ++k) {
					const float* v = kOrbTris + k * 6;
					// (a hair toward the eye: inside its glass, it'd be hidden by it)
					Vtx(Toward({ v[0], v[1], v[2] }, 0.35), v[3] + su, v[4] + sv, 8, oc, 0.9 * kOrbColor[3] * v[5]);
				}
				// (its glow card, Glow11, left out: no green haze round the orb)
			}
			DrawDust();
			if (!g_run || g_phase != Phase::Working) {
				return;
			}
			auto&        run = *g_run;
			const auto   ph = run.phase;
			const C3     ec = ECol(), G = GCol();
			const double R = g_lay.R, clock = g_clock;
			// the soul gems' glow: round their tips, brighter when they point true
			{
				const bool   solved = run.solvedAt >= 0;
				const double st = solved ? run.clock - run.solvedAt : 0;
				for (int i = 0; i < 3; ++i) {
					if (ph != hn::Phase::Wake && !solved) {
						break;
					}
					const Vec3   tip = GemTip(i);
					const bool   ok = GemOk(i), hov = ph == hn::Phase::Wake && g_hover == i;
					const double fade = ph == hn::Phase::Wake ? 1.0 : std::max(0.0, 1 - (run.clock - run.solvedAt - 1.1) / 0.6);
					if (fade <= 0) {
						continue;
					}
					Sprite(tip, (ok ? 3.2 : 2.2) + run.flare[i] * 2, Mix(G, { 1, 1, 1 }, 0.4), (ok ? 0.9 : 0.5) * fade);
					Sprite(g_lay.gems[i].p, 9 + run.flare[i] * 4 + (hov ? 3 : 0), G, (0.12 + (hov ? 0.12 : 0) + run.flare[i] * 0.2) * fade);
					for (int m = 0; m < 4; ++m) {
						const double a = clock * (1.2 + m * 0.3) + m * 1.6 + i * 2;
						const Vec3&  gp = g_lay.gems[i].p;
						Sprite({ gp.x + std::cos(a) * 7, gp.y + std::sin(a) * 7, gp.z + std::sin(a * 1.7) * 3 }, 0.45, G, 0.55 * fade);
					}
					if (ok) {
						// the soul beam: three strands twisting from the tip to the rune's heart
						const Vec3   c = ToW(0, 0, g_lay.zr + 4), d = c - tip, side = d.Cross({ 0, 0, 1 }).Normalized(), upv{ 0, 0, 1 };
						const double amp = solved ? 1.8 + st * 1.2 : 1.1, a = (solved ? 1 : 0.55) * fade;
						const int    n = 26;
						for (int k = 0; k < 3; ++k) {
							std::vector<Vec3> Pp;
							for (int j = 0; j <= n; ++j) {
								const double t = static_cast<double>(j) / n, phs = t * 9 - clock * 5 + k * 2.09, env = std::sin(t * kPi) * amp;
								Pp.push_back(tip + d * t + side * (std::cos(phs) * env) + upv * (std::sin(phs) * env));
							}
							// (faded in at the tip and out at the rune's heart: cut off there, its end was a hard edge)
							Ribbon(Pp, [](int) { return 0.6; }, G, [&](int j) { return a * 0.6 * BeamFade(static_cast<double>(j) / n); }, 5, 0.12);
						}
						std::vector<Vec3> Pc;
						for (int j = 0; j <= 12; ++j) {
							Pc.push_back(tip + d * (j / 12.0));
						}
						Ribbon(Pc, [](int) { return 2.4; }, G, [&](int j) { return a * 0.16 * BeamFade(j / 12.0); }, 1);
					}
				}
				if (solved && ph == hn::Phase::Wake) {
					const Vec3   c = ToW(0, 0, g_lay.zr + 4);
					const double k = std::min(1.0, st / 1.1);
					Sprite(c, 3 + k * 9, G, 0.4 + k * 0.6);
					Sprite(c, 1 + k * 3, { 1, 1, 1 }, 0.5 + k * 0.5);
				}
			}
			const double z = RuneZ();
			const bool   master = run.skill == 4;
			const double miss = run.miss, heat = (ph == hn::Phase::Bind || ph == hn::Phase::Done) ? run.tm.heat : 0.0;
			// pale colours (frost) bloom much harder than deep ones (fire): even them out
			const double ck = Clamp(0.6 / ((ec[0] + ec[1] + ec[2]) / 3.0), 0.62, 1);
			const C3     rc = Mul(miss > 0 ? Mix(ec, kRed, miss) : Mix(ec, { 1, 0.96f, 0.88f }, heat * heat * 0.75), ck);
			const double cover = run.Cover();
			if (ph != hn::Phase::Wake) {
				FlatGlow(ToW(0, 0, g_tableZ + 0.15), R * 1.7, rc, (0.035 + cover * 0.1) * (1 + run.flash * 0.6));
			}
			const C3   ghost = Mix(ec, { 1, 0.97f, 0.9f }, 0.55);
			const bool insc = ph == hn::Phase::Inscribe;
			for (int si = 0; si < static_cast<int>(run.strokes.size()); ++si) {
				auto&             s = run.strokes[si];
				std::vector<Vec3> Pw;
				Pw.reserve(s.pts.size());
				for (const auto& p : s.pts) {
					Pw.push_back(ToW(p.p, z));
				}
				const bool cur = si == run.cur && insc;
				// the guide: the pattern faintly in light, brighter just ahead, motes drifting along it the way to go
				if ((insc || ph == hn::Phase::Wake) && si >= run.cur && !(master && !cur)) {
					const int    from = cur ? s.idx : 0;
					const double dim = ph == hn::Phase::Wake ? 0.5 : 1;
					if (!master) {
						Neon(std::vector<Vec3>(Pw.begin() + from, Pw.end()), R * 0.08, ghost, (cur ? 0.3 : 0.12) * dim);
					}
					if (cur) {
						const int         ahead = std::min(static_cast<int>(Pw.size()), s.idx + 20);
						std::vector<Vec3> seg(Pw.begin() + s.idx, Pw.begin() + ahead);
						const int         sn = static_cast<int>(seg.size());
						Neon(seg, [&](int) { return R * 0.085; }, ghost, [sn](int k) { return 0.55 * (1 - static_cast<double>(k) / sn); });
						for (int m = 0; m < 3; ++m) {
							const double t = std::fmod(clock * 0.55 + m / 3.0, 1.0), k = s.idx + t * std::min(26, static_cast<int>(Pw.size()) - 1 - s.idx);
							const int    k0 = static_cast<int>(std::floor(k)), k1 = std::min(static_cast<int>(Pw.size()) - 1, k0 + 1);
							if (k0 >= static_cast<int>(Pw.size())) {
								continue;
							}
							FlatGlow(Pw[k0] + (Pw[k1] - Pw[k0]) * (k - k0), R * 0.07, ghost, 0.9 * std::sin(t * kPi));
						}
					}
				}
				// what's been poured: living light along the line, one even thickness, its brightness eased along it
				const int npts = static_cast<int>(s.pts.size());
				int       run0 = -1;
				auto      flush = [&](int end) {
                    if (run0 < 0 || end - run0 < 1) {
                        run0 = -1;
                        return;
                    }
                    std::vector<Vec3>   seg(Pw.begin() + run0, Pw.begin() + end + 1);
                    std::vector<double> q;
                    for (int j = run0; j <= end; ++j) {
                        q.push_back(s.pts[j].q);
                    }
                    const bool   whole = run0 == 0 && end == npts - 1;
                    const double pulse = (ph == hn::Phase::Bind || ph == hn::Phase::Done) ? 0.85 + heat * 0.6 + run.flash * 0.5 : 1;
                    const int    qn = static_cast<int>(q.size());
                    std::vector<double> qa(qn);
                    for (int k = 0; k < qn; ++k) {
                        double t = 0;
                        int    c = 0;
                        for (int j = std::max(0, k - 4); j <= std::min(qn - 1, k + 4); ++j) {
                            t += q[j], ++c;
                        }
                        qa[k] = t / c;
                    }
                    Neon(seg, [&](int) { return R * 0.17 * s.weight; }, rc, [&](int k) { return (0.5 + 0.5 * qa[k]) * pulse; }, whole);
                    run0 = -1;
				};
				for (int i = 0; i < npts; ++i) {
					if (s.pts[i].q > 0) {
						if (run0 < 0) {
							run0 = std::max(0, i - 1);
						}
					} else {
						flush(i - 1);
					}
				}
				flush(npts - 1);
				if (cur) {
					const Vec3   p = Pw[s.idx];
					const double pu = 0.5 + 0.5 * std::sin(clock * 5);
					FlatGlow(p, R * (0.13 + pu * 0.03), ec, run.engaged ? 0.15 : 0.4);
					Neon(RingPts(s.pts[s.idx].p, 0.06 + pu * 0.02, z, 48), R * 0.022, { 1, 1, 1 }, 0.8);
				}
			}
			// the ornament: hairlines, nodes and ticks that light in turn as the rune fills, brightest when it is bound
			if (ph != hn::Phase::Wake) {
				const auto&  dec = g_glyph->decor;
				const int    n = static_cast<int>(dec.size());
				const double glowK = (ph == hn::Phase::Bind || ph == hn::Phase::Done) ? 1 + heat * 0.8 + run.flash * 0.5 : 1;
				for (int i = 0; i < n; ++i) {
					const double k = Clamp((cover * 1.25 - static_cast<double>(i) / n * 0.9) * 4);
					if (k <= 0) {
						continue;
					}
					std::vector<Vec3> Pw;
					for (const auto& p : dec[i].pts) {
						Pw.push_back(ToW(p, z - 0.05));
					}
					Neon(Pw, R * 0.05, rc, 0.42 * k * glowK);
				}
				// untraced detail: faintly part of the pattern, then lit at full weight in turn as the rune fills
				const auto& lit = g_glyph->lit;
				const int   na = static_cast<int>(lit.size());
				for (int i = 0; i < na; ++i) {
					const double      k = Clamp((cover * 1.3 - 0.25 - static_cast<double>(i) / std::max(1, na) * 0.45) * 4);
					std::vector<Vec3> Pw;
					for (const auto& p : lit[i].pts) {
						Pw.push_back(ToW(p, z));
					}
					if (k < 1 && insc) {
						Neon(Pw, R * 0.08, ghost, 0.12 * (1 - k));
					}
					if (k > 0) {
						Neon(Pw, R * 0.17 * lit[i].weight, rc, (0.45 + 0.55 * k) * k * glowK);
					}
				}
			}
			// the wisp: a bright heart, a halo, a flowing tail and two motes round it
			if (run.hasWisp && insc) {
				const C3     c = run.spill ? kRed : ec;
				const double f = 0.85 + 0.15 * std::sin(clock * 11);
				const Vec3   w = ToW(run.wisp, z + 0.6);
				if (run.trail.size() > 2) {
					std::vector<Vec3> T;
					for (const auto& t : run.trail) {
						T.push_back(ToW(t, z + 0.6));
					}
					const double tn = static_cast<double>(T.size());
					Ribbon(T, [&](int k) { return R * 0.045 * (1 - k / tn); }, c, [&](int k) { return 0.45 * (1 - k / tn); }, 5, 1 / R);
				}
				FlatGlow({ w.x, w.y, w.z - 0.3 }, R * 0.17 * f, c, 0.22);
				Sprite({ w.x, w.y, w.z + R * 0.05 }, R * 0.045, { 1, 1, 1 }, 0.65);
				for (int m = 0; m < 2; ++m) {
					const double a = clock * 6 + m * kPi;
					Sprite({ w.x + std::cos(a) * R * 0.1, w.y + std::sin(a) * R * 0.1, w.z + std::sin(a * 2) * 1 }, R * 0.018, { 1, 1, 1 }, 0.55);
				}
			}
			// tempering: a heat ring round the rune filling as it heats, the band marked on it
			if (ph == hn::Phase::Bind || ph == hn::Phase::Done) {
				const auto&  tm = run.tm;
				const double LR = 1.16, h = tm.heat;
				const int    L = std::min(tm.layer, hn::kLayers - 1);
				const double lo = tm.bands[L][0], hi = tm.bands[L][1];
				const double a0 = -kPi / 2;
				auto         arc = [&](double v) { return a0 + v * kPi * 2; };
				if (!tm.slam) {
					Neon(RingPts({ 0, 0 }, LR, z, 128), R * 0.03, { 1, 0.95f, 0.9f }, 0.15);
					Neon(RingPts({ 0, 0 }, LR + 0.05, z + 0.6, 64, arc(lo), arc(hi)), R * 0.16, { 0.35f, 1, 0.4f }, 0.45 + (h >= lo && h <= hi ? 0.45 + 0.25 * std::sin(clock * 20) : 0));
					Neon(RingPts({ 0, 0 }, LR + 0.05, z + 0.6, 64, arc(lo), arc(hi)), R * 0.05, { 0.6f, 1, 0.6f }, 0.9);
					for (const double v : { lo, hi }) {
						Sprite(ToW(std::cos(arc(v)) * (LR + 0.05), std::sin(arc(v)) * (LR + 0.05), z + 0.6), R * 0.07, { 0.5f, 1, 0.5f }, 0.9);
					}
					if (h > 0.005) {
						const C3 hc = h > hi ? Mix({ 1, 0.55f, 0.3f }, kRed, (h - hi) / (1 - hi)) : Mix(rc, { 1, 0.95f, 0.85f }, h * 0.8);
						Neon(RingPts({ 0, 0 }, LR, z + 0.3, std::max(8, static_cast<int>(std::round(180 * h))), a0, arc(h)), R * (0.07 + h * 0.05), hc, 0.9);
						const Vec3 tip = ToW(std::cos(arc(h)) * LR, std::sin(arc(h)) * LR, z + 0.3);
						Sprite(tip, R * (0.12 + h * 0.1), hc, 0.7);
						Sprite(tip, R * 0.04, { 1, 1, 1 }, 1);
					}
					for (int i = 0; i < hn::kLayers; ++i) {
						const Vec3 p = ToW((i - 1) * 0.16, LR + 0.2, z);
						const bool has = i < static_cast<int>(tm.res.size());
						const double r = has ? tm.res[i] : -1;
						Sprite(p, R * 0.06, !has ? C3{ 0.5f, 0.5f, 0.5f } : r == 0 ? kRed : r > 0.85 ? C3{ 1, 0.9f, 0.55f } : ec, has ? 0.9 : 0.25);
					}
					if (h > 0.5) {
						Sprite(ToW(0, 0, z + 1), R * (1.2 + h * 0.8), Mix(rc, { 1, 1, 1 }, h * 0.5), (h - 0.5) * 0.16);
					}
				}
				// a ring of light down into the item with each layer, and the last one set
				g_waves.erase(std::remove_if(g_waves.begin(), g_waves.end(), [&](const Wave& w) { return clock - w.t >= 0.8; }), g_waves.end());
				for (const auto& w : g_waves) {
					const double t = (clock - w.t) / 0.8, a = (1 - t) * (1 - t);
					if (w.q == 2) {
						Ribbon(RingPts({ 0, 0 }, 0.2 + t * 2.4, ItemTop() + 0.6, 96), R * 0.08 * (1 - t), rc, a, 5, 1 / R);
					} else if (w.q < 0) {
						Ribbon(RingPts({ 0, 0 }, 0.9 + t * 0.6, z + 0.3, 96), R * 0.05 * (1 - t), kRed, a, 5, 1 / R);
					} else {
						Ribbon(RingPts({ 0, 0 }, 1 - t * 0.8, z - t * (z - ItemTop() - 0.5), 96), R * 0.05 * (1 - t * 0.5), rc, a * (0.4 + w.q * 0.6), 5, 1 / R);
					}
				}
			}
			if (run.flash > 0) {
				Sprite(ToW(0, 0, z + 2), R * 1.9, rc, run.flash * 0.16);
			}
			// sparks: short streaks along their motion
			for (const auto& p : g_parts) {
				const double de = (p.p - g_cam.eye).Length();
				if (de < 70) {
					continue;  // a spark flying into the camera would streak across the screen
				}
				const double sp = std::max(1e-6, p.v.Length()), len = std::min(sp * 0.035, 1.6);
				const double a = p.life / p.max * std::min(1.0, (de - 70) / 60);
				const Vec3   tail = p.p - p.v * (len / sp);
				Ribbon({ tail, p.p }, [&](int) { return p.s * 0.5; }, p.c, [a](int k) { return k ? a : 0.0; }, 1);
				Sprite(p.p, p.s * 1.4, p.c, a * 0.6);
			}
		}

		// ---------------------------------------------------------------- the scene each frame: props, lights, camera
		void Look(double a_dt)
		{
			// the props, once the game's meshes have said how big they are
			if (!P.itemFit && P.item >= 0 && Scene::Bounds(P.item, P.itemLo, P.itemHi)) {
				P.itemFit = true;
				Layout();
			}
			if (!P.gemFit && P.gems[0] >= 0 && Scene::Bounds(P.gems[0], P.gemLo, P.gemHi)) {
				P.gemFit = true;
			}
			// the enchanter: where the game's own mesh sits at the origin, so its table top, candles and orb are where the
			// lab puts the item, gems, flames and swirl. A replacer modelled elsewhere around its origin (a table set back
			// or to one side) is moved to sit where the game's does: its footprint centred on the game's, its feet on the floor.
			if (!P.benchFit && P.bench >= 0) {
				Vec3 lo, hi;
				if (Scene::Bounds(P.bench, lo, hi)) {
					P.benchFit = true;
					Scene::Hide(P.bench, false);
					spdlog::info("The enchanter measures ({:.1f}, {:.1f}, {:.1f}) .. ({:.1f}, {:.1f}, {:.1f})", lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
					// the game's enchantingworkbench01.nif: x -89 .. 89, y -64.5 .. 57.1, standing on z 0
					Vec3 shift{ 0.0 - (lo.x + hi.x) / 2, (-64.5 + 57.1) / 2 - (lo.y + hi.y) / 2, 0.0 - lo.z };
					if (std::abs(shift.x) > 3 || std::abs(shift.y) > 3 || std::abs(shift.z) > 3) {
						Scene::Place(P.bench, shift, Quat{}, 1.0f);
						spdlog::info("  not where the game's own sits (a replacer?): moved by ({:.1f}, {:.1f}, {:.1f}) to line up with it", shift.x, shift.y, shift.z);
					} else {
						shift = {};
					}
					// its candles' flames where its own AddOnNodes are (a replacer's candles stand elsewhere)
					g_flames.clear();
					for (const auto& n : Scene::NodesStartingWith(P.bench, "AddOnNode")) {
						g_flames.push_back({ n.x + shift.x, n.y + shift.y, n.z + shift.z });
					}
					spdlog::info("  its candles: {} flame(s){}", g_flames.size(), g_flames.empty() ? " in the mesh, so the game's own enchanter's are used" : "");
					for (const auto& f : g_flames) {
						spdlog::info("    flame at ({:.1f}, {:.1f}, {:.1f})", f.x, f.y, f.z);
					}
					for (const auto& b : Scene::ShapeBoxes(P.bench)) {  // (where its parts sit)
						spdlog::info("    part '{}': ({:.1f}, {:.1f}, {:.1f}) .. ({:.1f}, {:.1f}, {:.1f})", b.name, b.lo.x, b.lo.y, b.lo.z, b.hi.x, b.hi.y, b.hi.z);
					}
					P.benchShift = shift;
				}
			}
			// the table top under the item: a replacer's may stand higher than the game's (Ruins Clutter Improved's by 2),
			// and an item laid at the game's height sank into it
			if (P.benchFit && !P.topFit && P.bench >= 0) {
				double    z = 0;
				const Vec3 sh = P.benchShift;
				const int st = Scene::SurfaceZ(P.bench, kCenter.x - sh.x, kCenter.y - sh.y, 25, kGameTableZ - 15 - sh.z, kGameTableZ + 15 - sh.z, z);
				if (st == 2) {
					P.topFit = true;
					const double top = z + sh.z;
					if (std::abs(top - g_tableZ) > 0.3) {
						spdlog::info("  its table top stands at z {:.1f} (the game's {:.1f}): the item, rune and gems set on it", top, kGameTableZ);
						g_tableZ = top;
						Layout();  // (an item not yet measured is laid at its new height once it is)
					}
				} else if (st == 3 || ++P.topTries > 240) {
					P.topFit = true;
					spdlog::info("  its table top: not found under the item, the game's height kept");
				}
			}
			// a replacer with fewer flame points than candles (its candles modelled without the game's AddOnNodes): the
			// flames on the candles' own tops, found from its wax and candle shapes
			if (P.benchFit && !P.wicksFit && P.bench >= 0) {
				std::vector<Vec3> tops;
				const int         st = Scene::CandleTops(P.bench, tops);
				if (st != 0) {
					P.wicksFit = true;
					const auto nodes = Scene::NodesStartingWith(P.bench, "AddOnNode").size();
					if (st == 2 && tops.size() >= 2 && tops.size() > nodes) {
						g_flames.clear();
						for (const auto& t : tops) {
							g_flames.push_back({ t.x + P.benchShift.x, t.y + P.benchShift.y, t.z + 0.6 + P.benchShift.z });  // (up off the rim onto the wick)
						}
						spdlog::info("  its candles have {} flame point(s) for {} candle(s): the flames put on the candles' tops instead", nodes, tops.size());
						for (const auto& f : g_flames) {
							spdlog::info("    flame at ({:.1f}, {:.1f}, {:.1f})", f.x, f.y, f.z);
						}
					} else if (st == 2) {
						spdlog::info("  its candle shapes: {} top(s) found, its {} flame point(s) kept", tops.size(), nodes);
					}
				}
			}
			const C3 ec = ECol(), G = GCol();
			// the soul gems
			for (int i = 0; i < 3; ++i) {
				if (P.gems[i] < 0) {
					continue;
				}
				if (!P.gemFit) {
					Scene::Hide(P.gems[i], true);
					continue;
				}
				auto& lk = Scene::LookOf(P.gems[i]);
				if (!g_run || g_phase != Phase::Working) {
					// one gem waiting beside the item on the table
					const bool show = i == 0;
					Scene::Hide(P.gems[i], !show);
					if (show) {
						const double s = GemScale();
						const Quat   q = Quat::FromAxisAngle({ 0, 0, 1 }, g_clock * 0.2);
						const Vec3   c{ (P.gemLo.x + P.gemHi.x) / 2, (P.gemLo.y + P.gemHi.y) / 2, 0 };
						const Vec3   at{ kCenter.x - g_lay.GR * 1.05, kCenter.y + 6, g_tableZ - P.gemLo.z * s };
						Scene::Place(P.gems[i], at - q.Rotate(c * s), q, static_cast<float>(s));
						for (int k = 0; k < 3; ++k) {
							lk.emissive[k] = G[k] * 0.12f;
						}
					}
					continue;
				}
				auto&        run = *g_run;
				const bool   solved = run.solvedAt >= 0, gone = solved && run.phase != hn::Phase::Wake;
				const double shrink = solved ? Clamp(1 - (run.clock - run.solvedAt - 0.9) / 0.7) : 1;
				if (shrink <= 0) {
					Scene::Hide(P.gems[i], true);
					continue;
				}
				Scene::Hide(P.gems[i], false);
				const double h = g_lay.gems[i].toC + run.disp[i], bob = std::sin(g_clock * 1.3 + i * 2) * 0.8;
				PlaceGem(i, h, bob, g_clock * 0.35 + i, 1 - (1 - shrink) * (1 - shrink));
				const bool   ok = run.turns[i] % 3 == 0, hov = run.phase == hn::Phase::Wake && g_hover == i;
				const double e = gone ? 0.03 : (0.15 + (ok ? 0.2 : 0) + (hov ? 0.25 : 0) + run.flare[i] * 0.5);
				for (int k = 0; k < 3; ++k) {
					lk.emissive[k] = static_cast<float>(G[k] * e);
					lk.tint[k] = gone ? (k == 2 ? 0.6f : 0.55f) : 1.0f;
				}
			}
			// the item: glowing with the enchantment as the rune is tempered into it
			if (P.item >= 0 && P.itemFit) {
				auto&  lk = Scene::LookOf(P.item);
				double glow = 0;
				if (g_run && g_phase == Phase::Working && (g_run->phase == hn::Phase::Bind || g_run->phase == hn::Phase::Done)) {
					const auto& tm = g_run->tm;
					glow = std::max(tm.slam ? g_run->flash : 0.0, tm.heat * 0.7 + std::min(tm.layer, hn::kLayers) * 0.12);
				}
				for (int k = 0; k < 3; ++k) {
					lk.emissive[k] = static_cast<float>(ec[k] * glow * 0.35);
				}
			}
			// the room, and its light: the candles, a little cold fill, and the rune's (or the wisp's, or the gems') own
			MakeRoom();
			{
				auto room = g_room;
				Scene::SetMeshes(std::move(room));
			}
			Render3D::Frame f;
			f.own = true;
			f.backdrop[0] = 0.1f, f.backdrop[1] = 0.09f, f.backdrop[2] = 0.085f;
			f.fog = 0.0027f;
			f.fogColor[0] = 0.02f, f.fogColor[1] = 0.016f, f.fogColor[2] = 0.015f;
			const Vec3 kd = (Vec3{ 0, 24, 104 } - Vec3{ 0, -28, 64 }).Normalized();
			f.keyDir[0] = static_cast<float>(kd.x), f.keyDir[1] = static_cast<float>(kd.y), f.keyDir[2] = static_cast<float>(kd.z);
			const double fl = (Flick(0) + Flick(5)) * 0.5;
			f.keyColor[0] = static_cast<float>(0.45 * fl), f.keyColor[1] = static_cast<float>(0.27 * fl), f.keyColor[2] = static_cast<float>(0.13 * fl);
			f.sky[0] = 0.11f, f.sky[1] = 0.1f, f.sky[2] = 0.125f;
			f.ground[0] = 0.06f, f.ground[1] = 0.052f, f.ground[2] = 0.062f;
			// the lamp: the rune's light, the wisp's, the gems', or the enchanter's green orb
			Vec3   lp{ 0, 43, 100 };
			double lr = 90;
			C3     lc = Mul({ 0.3f, 0.9f, 0.55f }, 0.5 + 0.1 * std::sin(g_clock * 2));
			if (g_run && g_phase == Phase::Working) {
				auto& run = *g_run;
				if (run.phase == hn::Phase::Wake) {
					lp = { kCenter.x, kCenter.y, g_lay.gemZ + 4 };
					lr = g_lay.GR * 3;
					lc = Mul(G, 0.6 + run.PointingTrue() * 0.35 + (run.solvedAt >= 0 ? 1 : 0));
				} else if (run.phase == hn::Phase::Inscribe) {
					lp = ToW(run.wisp, g_lay.zr + 3);
					lr = g_lay.R * 2.2;
					lc = Mul(run.spill ? kRed : ec, 0.75);
				} else {
					const double h = run.tm.heat;
					lp = ToW(0, 0, RuneZ() + g_lay.R * 0.3);
					lr = g_lay.R * 3.4;
					lc = Mul(run.miss > 0 ? kRed : Mix(ec, { 1, 0.95f, 0.85f }, h * 0.6), 0.45 + h * 1.6 + run.flash * 1.2);
				}
			}
			f.lamp[0] = static_cast<float>(lp.x), f.lamp[1] = static_cast<float>(lp.y), f.lamp[2] = static_cast<float>(lp.z), f.lamp[3] = static_cast<float>(lr);
			for (int k = 0; k < 3; ++k) {
				f.lampColor[k] = lc[k] * 1.6f;
			}
			Scene::SetPlace(f);
			Scene::SetFire({ 0, 24, 104 }, 1.0f);
			Scene::SetFireColor(static_cast<float>(1.23 * fl), static_cast<float>(0.74 * fl), static_cast<float>(0.37 * fl), 460.0f);
			Scene::SetShadowBox({ 0, -10, 64 }, 110.0f, 90.0f);
			Scene::SetTone(1.35f, 0.27f * Config::Get().glow, true);
			Scene::SetFxTextures(Scene::Texture("textures\\effects\\glowsoft01.dds"), Scene::Texture("textures\\effects\\candleflame01.dds"),
				Scene::Texture("textures\\effects\\candleglow01.dds"), Scene::Texture("textures\\clutter\\darkswirls.dds"));
			// the candles' wax lit by their flames, as the game's glow maps light it (flickering with them)
			if (P.bench >= 0) {
				static const char* const kWax[3] = { "table01:16", "table01:18", "table01:19" };
				static const float       kWaxCol[3][3] = { { 0.431f, 0.345f, 0.2f }, { 0.412f, 0.329f, 0.192f }, { 0.451f, 0.361f, 0.208f } };
				static const float       kWaxMul[3] = { 4.0f, 2.0f, 1.7f };
				auto&                    bl = Scene::LookOf(P.bench);
				bl.shapeGlow.clear();
				for (int i = 0; i < 3; ++i) {
					Scene::Look::ShapeGlow sg;
					sg.word = kWax[i];
					for (int k = 0; k < 3; ++k) {
						sg.rgb[k] = static_cast<float>(kWaxCol[i][k] * kWaxMul[i] * 0.12 * Flick(i * 3));
					}
					bl.shapeGlow.push_back(sg);
				}
			}

			// the camera: over the rune while working, back to see the whole enchanter otherwise
			Vec3   tgt;
			double dist, pitch;
			if (g_phase == Phase::Working) {
				tgt = g_lay.target, dist = g_lay.dist, pitch = 0.95;
			} else {
				tgt = { 0, -4, 84 }, dist = 235, pitch = 0.3;
			}
			float W = 1, H = 1;
			Overlay::ScreenSize(W, H);
			const double aspect = W / std::max(1.0f, H);
			if (aspect < 1.2) {
				dist *= 1.2 / aspect * 0.95;
			}
			dist /= std::max(0.3f, Config::Get().zoom);
			const double k = 1 - std::exp(-a_dt * 3);
			g_cam.target = g_cam.target + (tgt - g_cam.target) * k;
			g_cam.dist += (dist * g_view.zoom - g_cam.dist) * k;
			g_cam.yaw += (g_view.yaw - g_cam.yaw) * k;
			g_cam.pitch += (Clamp(pitch + g_view.pitch, 0.12, 1.35) - g_cam.pitch) * k;
			const double cp = std::cos(g_cam.pitch);
			g_cam.eye = g_cam.target + Vec3{ g_cam.dist * cp * std::sin(g_cam.yaw), -g_cam.dist * cp * std::cos(g_cam.yaw), g_cam.dist * std::sin(g_cam.pitch) };
			g_cam.fwd = (g_cam.target - g_cam.eye).Normalized();
			g_cam.right = g_cam.fwd.Cross({ 0, 0, 1 }).Normalized();
			g_cam.up = g_cam.right.Cross(g_cam.fwd);
			Scene::SetEye(g_cam.eye, g_cam.target, static_cast<float>(0.72 * 180 / kPi), true);

			BuildFx();
			auto mx = g_fxb[1], ad = g_fxb[0];
			Scene::SetFx(std::move(mx), std::move(ad), 0.8f, 1.2f);
		}

		// a take of the spell impact in the enchantment's element (fire, frost, shock, or the rest: arcane)
		std::string ElementTake()
		{
			static const char* const kEl[4] = { "arcane_", "fire_", "frost_", "shock_" };
			return std::string(kEl[std::clamp(g_job.def->snd, 0, 3)]) + std::to_string(static_cast<int>(Rnd() * 3) % 3);
		}

		// ---------------------------------------------------------------- the play: events into sounds, sparks and words
		void Events()
		{
			auto&      run = *g_run;
			const C3   ec = ECol(), G = GCol();
			const auto rw = [&] { return ToW(run.wisp, g_lay.zr + 0.5); };
			for (const auto& e : run.TakeEvents()) {
				using K = hn::Event::Kind;
				switch (e.kind) {
				case K::GemTurned:
					Bell(523 * std::pow(2.0, e.b / 6.0), 0.14);
					Audio::Take("gem_", 0.9f, 0.08f);  // a crystal tap
					Burst(GemTip(e.a), G, 10, 16, 0.6);
					Rumble(0.15f, 0.25f, 90);
					if (e.b == 3) {
						Bell(784, 0.2);
						Bell(1046.5, 0.16, 0.09);
					}
					break;
				case K::GemsSolved:
					GameSound::Play(GameSound::kCapture, 0.55f);
					Rumble(0.3f, 0.4f, 250);
					break;
				case K::Woken:
					Burst(ToW(0, 0, g_lay.zr + 3), G, 50, 40, 1.1);
					Flash(Tr("The souls are one. Bring the wisp to the glowing mark."), 2.6);
					break;
				case K::StrokeDone:
					GameSound::Play(((e.a + 1) % 2) ? GameSound::kRecharge1 : GameSound::kRecharge2, 0.45f);
					Burst(rw(), ec, 24, 26, 0.9);
					Rumble(0.2f, 0.35f, 140);
					break;
				case K::RuneDone:
					GameSound::Play(GameSound::kRuneCast, 0.4f);
					Flash(Tr("The rune is drawn. Now temper it into the item."), 2.4);
					break;
				case K::SoulOut:
					GameSound::Play(GameSound::kFail, 0.5f);
					Flash(Tr("The soul ran out before the rune was finished. Temper what there is."), 2.6);
					break;
				case K::Spilling:
					if (g_spillT <= 0) {
						g_spillT = 0.06 + Rnd() * 0.05;
						Audio::Take("spill_", 1.0f, 0.1f);
						Burst(ToW(run.wisp, g_lay.zr), kRed, 3, 18, 0.5, -40);
					}
					break;
				case K::Poured:
					{
						const double q = e.q;
						g_waves.push_back({ g_clock, q });
						// the layer set: a spell's impact in the enchantment's element, rising a little with each layer
						Audio::Play({ ElementTake(), static_cast<float>(0.35 + q * 0.45), static_cast<float>(0.85 + e.a * 0.08) });
						Bell(kScale[std::min(8, 2 + e.a * 2)], 0.12 + q * 0.2, 0.0, "chime_0");
						Burst(ToW(0, 0, ItemTop() + 1), q > 0.6 ? ec : C3{ 1, 0.7f, 0.4f }, static_cast<int>(std::round(10 + q * 30)), 30 + q * 20, 1);
						Flash(Tr(e.word) + ".", 1);
						Rumble(static_cast<float>(0.2 + q * 0.3), 0.5f, 160);
					}
					break;
				case K::Cracked:
					GameSound::Play(GameSound::kItemDestroy, 0.6f);
					Audio::Take("crack_", 1.0f, 0.05f);  // glass breaking: the rune cracks
					Burst(ToW(0, 0, g_lay.zr + 2), kRed, 40, 45, 0.9, -50);
					g_waves.push_back({ g_clock, -1 });
					Flash(Tr("Too much: the rune cracks and the layer is lost."), 1.6);
					Rumble(0.9f, 0.7f, 400);
					break;
				case K::Bound:
					{
						static const char* const kSnd[4] = { GameSound::kEnchOther, GameSound::kEnchFire, GameSound::kEnchFrost, GameSound::kEnchShock };
						Audio::Play({ ElementTake(), 1.0f, 0.8f });  // (deeper: the whole rune set)
						GameSound::Play(kSnd[std::clamp(g_job.def->snd, 0, 3)], 0.6f);
						Burst(ToW(0, 0, ItemTop() + 1), ec, 70, 55, 1.3);
						g_waves.push_back({ g_clock, 2 });
						Flash(Tr(e.word), 1.6);
						Rumble(0.6f, 0.8f, 350);
					}
					break;
				default:
					break;
				}
			}
		}

		// the little things each step: the soul flowing to the rune, the pour's sparkle, the heat's sparks and hiss
		void Flourish(double dt)
		{
			auto&    run = *g_run;
			const C3 ec = ECol(), G = GCol();
			g_spillT -= dt;
			if (run.phase == hn::Phase::Wake && run.solvedAt >= 0 && Rnd() < dt * 60) {
				const int  i = static_cast<int>(Rnd() * 3) % 3;
				const Vec3 tip = GemTip(i);
				g_parts.push_back({ tip, (ToW(0, 0, g_lay.zr + 4) - tip) * 1.6, 0, 0.6, 0.6, G, 0.22 });
			}
			if (run.phase == hn::Phase::Inscribe && run.engaged && Rnd() < dt * 50) {
				g_parts.push_back({ ToW(run.wisp, g_lay.zr + 0.5), { (Rnd() - 0.5) * 8, (Rnd() - 0.5) * 8, 10 + Rnd() * 14 }, 0, 0.9, 0.9, run.spill ? kRed : ec, 0.15 + Rnd() * 0.15 });
			}
			if (run.phase == hn::Phase::Bind) {
				const auto& tm = run.tm;
				if (tm.hold && tm.armed && tm.cool <= 0 && !tm.slam) {
					if (Rnd() < dt * (10 + tm.heat * 70)) {
						const double a = Rnd() * 6.283, r = Rnd();
						g_parts.push_back({ ToW(std::cos(a) * r, std::sin(a) * r, RuneZ() + 0.3), { (Rnd() - 0.5) * 6, (Rnd() - 0.5) * 6, 12 + tm.heat * 40 * Rnd() }, 0, 0.7, 0.7,
							Mix(ec, { 1, 1, 1 }, tm.heat * 0.7), 0.12 + tm.heat * 0.2 });
					}
					g_hissT -= dt;
					if (tm.heat > 0.9 && g_hissT <= 0) {
						g_hissT = 0.08;
						Audio::Take("hiss_", static_cast<float>(0.08 + (tm.heat - 0.9) * 1.2), 0.1f);
					}
				}
			}
		}

		void StepParts(double dt)
		{
			for (auto& p : g_parts) {
				p.life -= dt;
				p.v.z += p.g * dt;
				p.v = p.v * std::exp(-dt * 1.6);
				p.p = p.p + p.v * dt;
			}
			g_parts.erase(std::remove_if(g_parts.begin(), g_parts.end(), [](const Part& p) { return p.life <= 0; }), g_parts.end());
		}

		void SoulLoop()
		{
			float v = 0, r = 1;
			if (g_run && g_phase == Phase::Working) {
				auto& run = *g_run;
				if (run.phase == hn::Phase::Wake) {
					const int ok = run.PointingTrue();
					v = static_cast<float>(0.08 + ok * 0.12), r = static_cast<float>(0.7 + ok * 0.12);
				} else if (run.phase == hn::Phase::Inscribe) {
					v = run.engaged ? 0.5f : 0.12f, r = static_cast<float>(run.engaged ? 0.8 + run.wv * 0.25 : 0.8);
				} else if (run.phase == hn::Phase::Bind) {
					v = static_cast<float>(0.08 + run.tm.heat * 0.6), r = static_cast<float>(0.55 + run.tm.heat * 1.1);
				}
			}
			GameSound::Loop("soul", GameSound::kSoulLoop, v, std::clamp(r, 0.3f, 2.0f));
		}

		int PickGem()
		{
			int    best = -1;
			double bd = 1e9;
			for (int i = 0; i < 3; ++i) {
				float sx = 0, sy = 0;
				if (Scene::Project(g_lay.gems[i].p, sx, sy)) {
					const double d = std::hypot(sx - g_mx, sy - g_my);
					if (d < bd) {
						bd = d, best = i;
					}
				}
			}
			float ax = 0, ay = 0, bx = 0, by = 0;
			double reach = S(32);
			if (Scene::Project(g_lay.gems[0].p, ax, ay) && Scene::Project(g_lay.gems[0].p + g_cam.right * (GemHalf() * 1.4), bx, by)) {
				reach = std::max(reach, static_cast<double>(std::hypot(bx - ax, by - ay)));
			}
			return bd < reach ? best : -1;
		}

		// ---------------------------------------------------------------- input
		void ProcessActs()
		{
			std::vector<Act> acts;
			{
				std::lock_guard lk(g_actMtx);
				acts.swap(g_acts);
			}
			for (const auto a : acts) {
				switch (a) {
				case Act::ByHand:
					if (g_phase == Phase::Ask) {
						StartRun();
					}
					break;
				case Act::Quick:
					if (g_phase == Phase::Ask) {
						spdlog::info("Quick: the game's own {} is kept", g_job.name);
						GameSound::Play(GameSound::kItemCreate, 0.7f);
						CloseWork();
						return;
					}
					break;
				case Act::Abandon:
					if (g_phase == Phase::Working) {
						g_confirm = true;
					}
					break;
				case Act::AbandonYes:
					spdlog::info("Stopped: the game's own {} is kept", g_job.name);
					CloseWork();
					return;
				case Act::AbandonNo:
					g_confirm = false;
					break;
				case Act::Done:
					if (g_phase == Phase::Result) {
						Apply();
						CloseWork();
						return;
					}
					break;
				}
			}
		}

		bool g_rbWas = false;
		void HandleInput()
		{
			float mx = 0, my = 0;
			Overlay::MousePos(mx, my);
			// right-drag (the controller's left trigger with the stick) to look round
			if (g_view.drag) {
				g_view.yaw = Clamp(g_view.yaw - (mx - g_view.lx) * 0.005, -1.2, 1.2);
				g_view.pitch = Clamp(g_view.pitch + (my - g_view.ly) * 0.004, -0.45, 0.5);
			}
			g_view.lx = mx, g_view.ly = my;
			g_mx = mx, g_my = my;
			if (const int w = Overlay::TakeWheel()) {
				g_view.zoom = Clamp(g_view.zoom * std::pow(w < 0 ? 1.08 : 0.93, std::abs(w)), 0.55, 1.8);
			}
			const bool working = g_phase == Phase::Working && !g_confirm;
			for (const auto& pr : Overlay::TakePresses()) {
				if (pr.button == 1) {
					g_view.drag = pr.down && !pr.onUi;
					continue;
				}
				if (pr.button != 0) {
					continue;
				}
				if (pr.down && pr.onUi) {
					continue;
				}
				g_lmb = pr.down;
				if (pr.down && working && g_run && g_run->phase == hn::Phase::Wake) {
					const int i = PickGem();
					if (i >= 0) {
						g_run->TurnGem(i);
					}
				}
			}
			if (!Overlay::ButtonHeld(0)) {
				g_lmb = false;
			}
			if (!Overlay::ButtonHeld(1)) {
				g_view.drag = false;
			}
			// the controller's right shoulder: the right gem (a tap of it is Enter too)
			const bool rb = Overlay::UsingPad() && Overlay::KeyHeld(0x11);
			if (rb && !g_rbWas && working && g_run && g_run->phase == hn::Phase::Wake) {
				g_run->TurnGem(2);
			}
			g_rbWas = rb;
			for (const int k : Overlay::TakeKeys()) {
				switch (k) {
				case 0x02:  // 1, 2, 3: the gems left to right
				case 0x03:
				case 0x04:
					if (working && g_run) {
						g_run->TurnGem(k - 0x02);
					}
					break;
				case Overlay::kPadPumpKey:  // LB: the left gem
					if (working && g_run) {
						g_run->TurnGem(0);
					}
					break;
				case 0x21:  // F (Y): the gem behind
					if (working && g_run) {
						g_run->TurnGem(1);
					}
					break;
				case 0x2E:  // C (the pad's up): the view as it was
					g_view.yaw = g_view.pitch = 0;
					g_view.zoom = 1;
					break;
				case 0x32:  // M (Back): sound off and on
				case Overlay::kPadSoundKey:
					Audio::SetMuted(!Audio::Muted());
					break;
				case 0x1C:  // Enter
					if (g_phase == Phase::Ask) {
						Post(Act::ByHand);
					} else if (g_confirm) {
						Post(Act::AbandonYes);
					} else if (g_phase == Phase::Result) {
						Post(Act::Done);
					}
					break;
				case 0x0F:  // Tab
				case 0x01:  // Esc
					if (g_phase == Phase::Ask) {
						Post(Act::Quick);
					} else if (g_confirm) {
						Post(Act::AbandonNo);
					} else if (g_phase == Phase::Working) {
						Post(Act::Abandon);
					} else if (g_phase == Phase::Result) {
						Post(Act::Done);
					}
					break;
				default:
					break;
				}
			}
			// the pointer on the rune's plane
			double wx = 0, wy = 0;
			g_onTable = Scene::Unproject(static_cast<float>(g_mx), static_cast<float>(g_my), g_lay.zr, wx, wy);
			if (g_onTable) {
				g_mu = ToU({ wx, wy, g_lay.zr });
			}
			g_hover = working && g_run && g_run->phase == hn::Phase::Wake ? PickGem() : -1;
		}

		// ---------------------------------------------------------------- the interface: the preview's HUD, at its 80%
		ImU32 kInkC = IM_COL32(235, 229, 214, 255);
		ImU32 kDimC = IM_COL32(166, 159, 143, 255);
		ImU32 kEmber = IM_COL32(255, 179, 90, 255);
		ImU32 kOk = IM_COL32(159, 211, 138, 255);
		ImU32 kBad = IM_COL32(255, 122, 92, 255);
		ImU32 kLegend = IM_COL32(232, 207, 122, 255);
		// the interface style (UiLook): its colours over the mod's own each frame
		const UiLook::Palette kOwnPal{ IM_COL32(235, 229, 214, 255), IM_COL32(166, 159, 143, 255), IM_COL32(255, 179, 90, 255), IM_COL32(159, 211, 138, 255), IM_COL32(255, 122, 92, 255), IM_COL32(232, 207, 122, 255) };
		void ApplyLook()
		{
			UiLook::Palette p;
			UiLook::Apply(Config::Get().uiStyle, p, kOwnPal);
			kInkC = p.ink, kDimC = p.dim, kEmber = p.ember, kOk = p.ok, kBad = p.bad, kLegend = p.legend;
			const Ui::Fonts& src = UiLook::Diary() ? Ui::FL : Ui::FM;  // (Dear Diary: the light condensed type)
			F.g13 = src.g13, F.g14 = src.g14, F.g15 = src.g15, F.g15b = src.g15b, F.g16 = src.g16, F.g17 = src.g17;
			F.g18 = src.g18, F.g19 = src.g19, F.g21 = src.g21, F.g30 = src.g30, F.g34 = src.g34, F.g46 = src.g46;
		}
		ImU32           Col(const C3& c, float a = 1.0f)
		{
			auto b = [](float v) { return static_cast<int>(std::round(std::clamp(v, 0.0f, 1.0f) * 255)); };
			return IM_COL32(b(c[0]), b(c[1]), b(c[2]), static_cast<int>(a * 255));
		}

		// a black band that fades at its ends, hairlines above and below that fade too (the preview's .band)
		void Band(ImDrawList* a_dl, ImVec2 a_a, ImVec2 a_b)
		{
			{  // (the style's own: a full-width band is a card, or the strip along the bottom; a narrower one a box)
				const ImVec2 ds = ImGui::GetIO().DisplaySize;
				if (a_b.x - a_a.x >= ds.x * 0.98f ? UiLook::Surface(a_dl, a_a, a_b, a_b.y < ds.y - 1.0f, S(1)) : UiLook::Box(a_dl, a_a, a_b, S(1))) {
					return;
				}
			}
			const float w = a_b.x - a_a.x, e = w * 0.18f;
			const ImU32 c0 = IM_COL32(0, 0, 0, 0), c1 = IM_COL32(0, 0, 0, 204);
			a_dl->AddRectFilledMultiColor(a_a, ImVec2(a_a.x + e, a_b.y), c0, c1, c1, c0);
			a_dl->AddRectFilled(ImVec2(a_a.x + e, a_a.y), ImVec2(a_b.x - e, a_b.y), c1);
			a_dl->AddRectFilledMultiColor(ImVec2(a_b.x - e, a_a.y), a_b, c1, c0, c0, c1);
			const ImU32 l0 = IM_COL32(235, 229, 214, 0), l1 = IM_COL32(235, 229, 214, 153);
			const float x0 = a_a.x + w * 0.12f, x1 = a_b.x - w * 0.12f, xm = (x0 + x1) * 0.5f, h = (std::max)(1.0f, g_ui);
			for (const float y : { a_a.y, a_b.y - h }) {
				a_dl->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(xm, y + h), l0, l1, l1, l0);
				a_dl->AddRectFilledMultiColor(ImVec2(xm, y), ImVec2(x1, y + h), l1, l0, l0, l1);
			}
		}
		void ShText(ImDrawList* a_dl, ImFont* a_f, ImVec2 a_p, ImU32 a_c, const std::string& a_s)
		{
			a_dl->AddText(a_f, a_f->FontSize, ImVec2(a_p.x, a_p.y + S(2)), IM_COL32(0, 0, 0, static_cast<int>(170 * ((a_c >> 24) & 255) / 255)), a_s.c_str());
			a_dl->AddText(a_f, a_f->FontSize, a_p, a_c, a_s.c_str());
		}
		float TW(ImFont* a_f, const std::string& a_s) { return a_f->CalcTextSizeA(a_f->FontSize, FLT_MAX, 0.0f, a_s.c_str()).x; }
		// a line with <b>...</b> runs in a colour of its own, centred
		void RichC(ImDrawList* a_dl, ImFont* a_f, float a_cx, float a_y, ImU32 a_c, ImU32 a_em, const std::string& a_s, bool a_shadow = true)
		{
			struct Run
			{
				std::string t;
				ImU32       c;
			};
			std::vector<Run> runs;
			std::size_t      i = 0;
			ImU32            cur = a_c;
			std::string      buf;
			while (i < a_s.size()) {
				if (a_s.compare(i, 3, "<b>") == 0) {
					runs.push_back({ buf, cur });
					buf.clear();
					cur = a_em;
					i += 3;
				} else if (a_s.compare(i, 4, "</b>") == 0) {
					runs.push_back({ buf, cur });
					buf.clear();
					cur = a_c;
					i += 4;
				} else {
					buf += a_s[i++];
				}
			}
			runs.push_back({ buf, cur });
			float w = 0;
			for (const auto& r : runs) {
				w += TW(a_f, r.t);
			}
			float x = a_cx - w * 0.5f;
			for (const auto& r : runs) {
				if (a_shadow) {
					ShText(a_dl, a_f, ImVec2(x, a_y), r.c, r.t);
				} else {
					a_dl->AddText(a_f, a_f->FontSize, ImVec2(x, a_y), r.c, r.t.c_str());
				}
				x += TW(a_f, r.t);
			}
		}
		// a bar as the preview's: its label and value above, a thin track
		void Bar(ImDrawList* dl, float x, float y, float w, const std::string& a_label, double v, ImU32 fill, float a = 1.0f)
		{
			ImFont* f = F.g15;
			dl->AddText(f, f->FontSize, ImVec2(x, y), Alpha(kDimC, a), a_label.c_str());
			const std::string pv = fmt::format("{}%", static_cast<int>(std::round(Clamp(v) * 100)));
			dl->AddText(f, f->FontSize, ImVec2(x + w - TW(f, pv), y), Alpha(kInkC, a), pv.c_str());
			const float ty = y + f->FontSize * 1.45f, th = S(8);
			dl->AddRectFilled(ImVec2(x, ty), ImVec2(x + w, ty + th), UiLook::Track(a));
			if (v > 0.002) {
				dl->AddRectFilled(ImVec2(x, ty), ImVec2(x + w * static_cast<float>(Clamp(v)), ty + th), Alpha(fill, a));
			}
			dl->AddRect(ImVec2(x - 1, ty - 1), ImVec2(x + w + 1, ty + th + 1), UiLook::TrackEdge(a));
		}
		void Pip(ImDrawList* dl, ImVec2 c, float r, ImU32 col, bool fill, bool dotIn = false)
		{
			const ImVec2 p[4] = { ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y) };
			if (fill) {
				dl->AddQuadFilled(p[0], p[1], p[2], p[3], col);
			} else {
				dl->AddQuad(p[0], p[1], p[2], p[3], col, (std::max)(1.0f, S(1.4f)));
			}
			if (dotIn) {
				dl->AddQuadFilled(ImVec2(c.x, c.y - r * 0.45f), ImVec2(c.x + r * 0.45f, c.y), ImVec2(c.x, c.y + r * 0.45f), ImVec2(c.x - r * 0.45f, c.y), col);
			}
		}

		// ---- #gauge: up top
		void Gauge(float W, float /*H*/)
		{
			auto&        run = *g_run;
			auto*        dl = ImGui::GetBackgroundDrawList();
			std::string  t, sub;
			double       z0 = 1, z1 = 1, n = 0;
			ImU32        sc = kDimC;
			int          pipsFrom = -1;
			if (run.phase == hn::Phase::Wake) {
				const int ok = run.PointingTrue();
				t = Tr("ALIGN"), n = ok / 3.0;
				sub = run.solvedAt >= 0 ? Tr("The souls flow") : TrF("{} of 3 point at the rune \xc2\xb7 {} turns", ok, run.clicks);
				sc = ok == 3 ? kOk : kDimC;
			} else if (run.phase == hn::Phase::Inscribe) {
				t = Tr("FLOW"), z0 = hn::kLo / hn::kVMax, z1 = hn::kHi / hn::kVMax, n = run.engaged ? run.wv / hn::kVMax : 0;
				sub = !run.engaged ? TrF("Stroke {} of {}", run.cur + 1, run.strokes.size()) : run.spill ? Tr("Spilling") : run.wv > hn::kHi ? Tr("Too fast: it runs thin") : run.wv < hn::kLo ? Tr("Too slow: the soul pools") : Tr("Even");
				if (run.engaged) {
					sc = run.spill || run.wv > hn::kHi ? kBad : run.wv < hn::kLo ? kEmber : kOk;
				}
			} else {
				const auto& tm = run.tm;
				const int   L = std::min(tm.layer, hn::kLayers - 1);
				const bool  fresh = run.clock - tm.lastAt < 0.9;
				t = Tr("TEMPER"), z0 = tm.bands[L][0], z1 = tm.bands[L][1], n = tm.heat;
				sub = tm.slam ? Tr("Bound") : fresh ? Tr(tm.last) : TrF("Layer {} of {}", tm.layer + 1, hn::kLayers);
				pipsFrom = 0;
				sc = fresh ? (tm.last == "True" ? kLegend : tm.last == "Good" ? kOk : tm.last == "Cracked" ? kBad : kEmber) : tm.heat > z1 ? kBad : tm.heat >= z0 ? kOk : kDimC;
			}
			const float w = (std::min)(S(460), W * 0.9f), x0 = W * 0.5f - w * 0.5f, y0 = S(56);
			ImFont*     ft = F.g30;
			const float h = S(8) + ft->FontSize * 1.05f + S(8) + S(12) + S(6) + F.g17->FontSize * 1.45f + S(10);
			Band(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
			float y = y0 + S(8);
			Text(dl, ft, ImVec2(W * 0.5f - Measure(ft, t, 0.09f) * 0.5f, y), kInkC, t, 0.09f);
			y += ft->FontSize * 1.05f + S(8);
			const float tx0 = x0 + S(26), tx1 = x0 + w - S(26), th = S(12);
			dl->AddRectFilled(ImVec2(tx0, y), ImVec2(tx1, y + th), IM_COL32(0, 0, 0, 140));
			if (z1 > z0) {
				dl->AddRectFilled(ImVec2(tx0 + (tx1 - tx0) * static_cast<float>(z0), y), ImVec2(tx0 + (tx1 - tx0) * static_cast<float>(z1), y + th), IM_COL32(159, 211, 138, 140));
			}
			dl->AddRect(ImVec2(tx0 - 1, y - 1), ImVec2(tx1 + 1, y + th + 1), IM_COL32(255, 255, 255, 51));
			const float nx = tx0 + (tx1 - tx0) * static_cast<float>(Clamp(n));
			dl->AddRectFilled(ImVec2(nx - S(3), y - S(6) - 1), ImVec2(nx + S(3), y + th + S(6) + 1), IM_COL32(0, 0, 0, 102));
			dl->AddRectFilled(ImVec2(nx - S(2), y - S(6)), ImVec2(nx + S(2), y + th + S(6)), IM_COL32(255, 255, 255, 255));
			y += th + S(6) + S(2);
			// the sub line, and the three layers' marks after it while tempering
			ImFont*     fs = F.g17;
			const float pipW = pipsFrom >= 0 ? S(14) * 3 + S(12) : 0.0f;
			const float sw = TW(fs, sub) + pipW, sx = W * 0.5f - sw * 0.5f;
			dl->AddText(fs, fs->FontSize, ImVec2(sx, y), sc, sub.c_str());
			if (pipsFrom >= 0) {
				const auto& res = run.tm.res;
				float       px = sx + TW(fs, sub) + S(12) + S(5);
				const float py = y + fs->FontSize * 0.55f;
				for (int i = 0; i < hn::kLayers; ++i) {
					if (i < static_cast<int>(res.size())) {
						if (res[i] > 0.85) {
							Pip(dl, ImVec2(px, py), S(5), sc, true);
						} else if (res[i] > 0) {
							Pip(dl, ImVec2(px, py), S(5), sc, false, true);
						} else {
							const float r = S(4);
							dl->AddLine(ImVec2(px - r, py - r), ImVec2(px + r, py + r), sc, S(1.6f));
							dl->AddLine(ImVec2(px - r, py + r), ImVec2(px + r, py - r), sc, S(1.6f));
						}
					} else {
						Pip(dl, ImVec2(px, py), S(5), sc, false);
					}
					px += S(14);
				}
			}
		}

		// ---- #panel: the hint and the three bars, along the bottom
		std::string HintText()
		{
			auto&      run = *g_run;
			const bool pad = Overlay::UsingPad();
			if (g_msgT > 0) {
				return g_msg;
			}
			if (run.phase == hn::Phase::Wake) {
				if (run.easyGems) {
					return pad ? Tr("Turn a <b>soul gem</b> with LB, Y and RB (or point and pull RT): point all three at the rune.")
					           : Tr("Click a <b>soul gem</b> to turn it: point all three at the rune.");
				}
				return pad ? Tr("Turn a <b>soul gem</b> with LB, Y and RB (or point and pull RT). Each turn moves its neighbour too: point all three at the rune.")
				           : Tr("Click a <b>soul gem</b> to turn it. Each turn moves its neighbour too: point all three at the rune.");
			}
			if (run.phase == hn::Phase::Inscribe) {
				return run.spill ? Tr("<b>Off the line:</b> the soul is spilling.")
				     : run.engaged ? Tr("Follow the line. Too fast and it runs thin; too slow and the soul pools.")
				     : Tr("Begin at the <b>glowing mark</b> and hold to pour the soul along the line.");
			}
			return Tr("Hold to pour the rune's power into the item, and <b>let go in the band</b>. Too hot and it cracks. Three layers.");
		}
		void Panel(float W, float H)
		{
			auto&       run = *g_run;
			auto*       dl = ImGui::GetBackgroundDrawList();
			ImFont*     fh = F.g18;
			const float barW = (std::min)(S(220), W * 0.27f), gap = std::clamp(W * 0.03f, S(12), S(34));
			const float barH = F.g15->FontSize * 1.45f + S(8);
			const float h = S(12) + fh->FontSize * 1.5f + S(8) + barH + S(16), y0 = H - h;
			Band(dl, ImVec2(0, y0), ImVec2(W, H));
			RichC(dl, fh, W * 0.5f, y0 + S(12) + (fh->FontSize * 1.5f - fh->FontSize) * 0.5f, kInkC, kEmber, HintText());
			const float y = y0 + S(12) + fh->FontSize * 1.5f + S(8);
			float       x = W * 0.5f - (barW * 3 + gap * 2) * 0.5f;
			const auto  s = run.GetStats();
			Bar(dl, x, y, barW, Tr("SOUL"), run.soul, Col(GCol()));
			x += barW + gap;
			Bar(dl, x, y, barW, Tr("RUNE"), s.rune, kLegend);
			x += barW + gap;
			Bar(dl, x, y, barW, Tr("PURITY"), s.purity, kOk);
		}

		// ---- #keys: bottom right, what does what
		void Keys(float W, float H)
		{
			if (g_phase != Phase::Working || g_confirm || !g_run) {
				return;
			}
			const bool pad = Overlay::UsingPad();
			const bool ps = Config::Get().padStyle == 1;
			std::vector<std::pair<std::string, std::string>> k;  // what, key
			const auto ph = g_run->phase;
			const char* rt = ps ? "R2" : "RT";
			if (ph == hn::Phase::Wake) {
				k.push_back({ Tr("Turn a gem"), pad ? (ps ? "L1 \xc2\xb7 Triangle \xc2\xb7 R1" : "LB \xc2\xb7 Y \xc2\xb7 RB") : Tr("Click") });
			} else if (ph == hn::Phase::Inscribe) {
				k.push_back({ Tr("Pour"), pad ? std::string(rt) : Tr("Hold") });
			} else {
				k.push_back({ Tr("Pour"), pad ? std::string(rt) : Tr("Hold") });
				k.push_back({ Tr("Set the layer"), Tr("Let go") });
			}
			k.push_back({ Tr("Look"), pad ? (ps ? "L2 + stick" : "LT + stick") : Tr("Right-drag") });
			k.push_back({ Tr("Abandon"), pad ? (ps ? "Circle" : "B") : "Esc" });
			k.push_back({ Tr("Sound"), pad ? (ps ? "Share" : "View") : "M" });
			auto*       dl = ImGui::GetForegroundDrawList();
			ImFont*     ft = F.g15;
			ImFont*     fk = F.g13;
			const float kh = fk->FontSize + S(4), lh = kh + S(6);
			// above the bottom panel
			const float panelH = S(12) + F.g18->FontSize * 1.5f + S(8) + F.g15->FontSize * 1.45f + S(8) + S(16);
			float       y = H - panelH - S(18) - lh * k.size();
			for (const auto& [what, key] : k) {
				const float kw = (std::max)(S(26), TW(fk, key) + S(14));
				const float x1 = W - S(18), kx = x1 - kw;
				ImU32 ktc = IM_COL32(255, 255, 255, 255);
				if (!UiLook::KeyCap(dl, ImVec2(kx, y), ImVec2(x1, y + kh), S(1), ktc)) {
					dl->AddRectFilled(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(0, 0, 0, 115), S(3));
					dl->AddRect(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(235, 229, 214, 140), S(3));
				}
				dl->AddText(fk, fk->FontSize, ImVec2(kx + (kw - TW(fk, key)) * 0.5f, y + (kh - fk->FontSize) * 0.5f), ktc, key.c_str());
				ShText(dl, ft, ImVec2(kx - S(8) - TW(ft, what), y + (kh - ft->FontSize) * 0.5f), kDimC, what);
				y += lh;
			}
		}

		// a button as the preview's: dark, a hairline border; the main one ember-brown
		bool Button(const char* a_id, const std::string& a_text, float a_x, float a_y, bool a_main, float* a_w = nullptr)
		{
			const std::string a_label = UiLook::Caps(a_text);
			ImFont*     f = F.g19;
			const float w = (std::max)(S(170), TW(f, a_label) + S(28)), h = S(46);
			if (a_w) {
				*a_w = w;
				return false;
			}
			auto*      dl = ImGui::GetWindowDrawList();
			bool       hov = false;
			const bool r = Clicked(a_id, ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), &hov, true);
			ImU32 btc = kInkC;
			if (UiLook::ButtonFace(dl, ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), a_main, hov, S(1), btc, kInkC, kDimC)) {
			} else if (a_main) {
				dl->AddRectFilledMultiColor(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), IM_COL32(58, 36, 20, 255), IM_COL32(58, 36, 20, 255), IM_COL32(34, 21, 12, 255), IM_COL32(34, 21, 12, 255));
				dl->AddRect(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), hov ? IM_COL32(220, 160, 100, 255) : IM_COL32(168, 112, 60, 255), S(2));
			} else {
				dl->AddRectFilled(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), IM_COL32(10, 9, 8, 168), S(2));
				dl->AddRect(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), hov ? IM_COL32(235, 229, 214, 153) : IM_COL32(235, 229, 214, 71), S(2));
			}
			dl->AddText(f, f->FontSize, ImVec2(a_x + (w - TW(f, a_label)) * 0.5f, a_y + (h - f->FontSize) * 0.5f), btc, a_label.c_str());
			return r;
		}
		int Buttons(const char* a_id, const std::vector<std::pair<std::string, bool>>& a_bs, float a_cx, float a_y)
		{
			float total = 0, w = 0;
			for (const auto& [t, p] : a_bs) {
				Button("", t, 0, 0, p, &w);
				total += w + S(12);
			}
			float x = a_cx - (total - S(12)) * 0.5f;
			int   hit = -1;
			for (std::size_t i = 0; i < a_bs.size(); ++i) {
				ImGui::PushID(a_id);
				ImGui::PushID(static_cast<int>(i));
				Button("", a_bs[i].first, 0, 0, a_bs[i].second, &w);
				if (Button("b", a_bs[i].first, x, a_y, a_bs[i].second)) {
					hit = static_cast<int>(i);
				}
				ImGui::PopID();
				ImGui::PopID();
				x += w + S(12);
			}
			return hit;
		}
		void Ornament(ImDrawList* a_dl, float a_cx, float a_y, float a_w)
		{
			if (UiLook::Ornament(a_dl, a_cx, a_y, a_w, S(1))) {
				return;
			}
			const ImU32 c0 = IM_COL32(235, 229, 214, 0), c1 = IM_COL32(235, 229, 214, 178);
			const float h = (std::max)(1.0f, g_ui);
			a_dl->AddRectFilledMultiColor(ImVec2(a_cx - a_w * 0.5f, a_y), ImVec2(a_cx, a_y + h), c0, c1, c1, c0);
			a_dl->AddRectFilledMultiColor(ImVec2(a_cx, a_y), ImVec2(a_cx + a_w * 0.5f, a_y + h), c1, c0, c0, c1);
			const float r = S(5.6f);
			a_dl->AddQuadFilled(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(0, 0, 0, 255));
			a_dl->AddQuad(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), kInkC, (std::max)(1.0f, g_ui));
		}
		std::string EffectLine(int a_v0, int a_v1, bool a_card, int a_qi)
		{
			const auto& d = *g_job.def;
			std::string s;
			if (d.flat) {
				s = Tr(d.name) + " " + Tr(d.unit);
			} else if (!a_card || a_v0 == a_v1) {
				s = TrF("{}: <b>{}</b> {}", Tr(d.name), a_v1, Tr(d.unit));
			} else {
				s = TrF("{}: {} \xe2\x86\x92 <b>{}</b> {}", Tr(d.name), a_v0, a_v1, Tr(d.unit));
			}
			(void)a_qi;
			return s;
		}

		// ---- Quick or by hand (the preview's opening card)
		void AskCard(float W, float H)
		{
			const float  h = S(28) + F.g18->FontSize * 1.45f + F.g46->FontSize * 1.05f + S(12) + S(12) + S(12) + F.g21->FontSize * 1.4f + S(14) + F.g18->FontSize * 1.45f + S(10) +
			                F.g16->FontSize * 1.45f + S(18) + S(46) + S(30);
			const float  y0 = H * 0.5f - h * 0.5f;
			BeginArea("##ask", ImVec2(0, y0), ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + h));
			float y = y0 + S(28);
			RichC(dl, F.g18, W * 0.5f, y, kDimC, kDimC, Tr("Arcane Enchanter"), false);
			y += F.g18->FontSize * 1.45f;
			const std::string t = Tr("ENCHANT");
			Text(dl, F.g46, ImVec2(W * 0.5f - Measure(F.g46, t, 0.09f) * 0.5f, y), kInkC, t, 0.09f);
			y += F.g46->FontSize * 1.05f + S(12);
			Ornament(dl, W * 0.5f, y + S(6), (std::min)(S(520), W * 0.8f));
			y += S(24);
			RichC(dl, F.g21, W * 0.5f, y, kInkC, kInkC, g_job.name, false);
			y += F.g21->FontSize * 1.4f + S(14) - S(10);
			const auto [v0, v1] = Values(1);
			std::string eff = EffectLine(v0, v1, false, 1);
			if (g_job.weapon) {
				eff += TrF(" \xc2\xb7 <b>{}</b> charge", g_job.charge);
			}
			eff += TrF(" \xc2\xb7 a {} soul", Tr(hn::kGems[g_job.gem].name));
			RichC(dl, F.g18, W * 0.5f, y, kDimC, kInkC, eff, false);
			y += F.g18->FontSize * 1.45f + S(10);
			const auto& c = Config::Get();
			RichC(dl, F.g16, W * 0.5f, y, IM_COL32(235, 229, 214, 204), IM_COL32(255, 255, 255, 255),
				TrF("<b>By hand:</b> a Fine rune is {:+.0f}%, Superb {:+.0f}%, Flawless {:+.0f}%; a Flawed one {:+.0f}%. Quick keeps the enchanter's own.", c.fine, c.superb, c.flawless, c.flawed), false);
			y += F.g16->FontSize * 1.45f + S(18);
			switch (Buttons("ask", { { Tr("Quick"), false }, { Tr("Enchant by Hand"), true } }, W * 0.5f, y)) {
			case 0: Post(Act::Quick); break;
			case 1: Post(Act::ByHand); break;
			default: break;
			}
			ImGui::End();
		}

		void ConfirmBox(float W, float H)
		{
			auto* bg = ImGui::GetBackgroundDrawList();
			bg->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 90));
			const float h = S(170), y0 = H * 0.42f - h * 0.5f;
			BeginArea("##confirm", ImVec2(0, y0), ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + h));
			RichC(dl, F.g21, W * 0.5f, y0 + S(36), kInkC, kEmber, Tr("Abandon the rune? <b>The enchanter's own enchantment</b> is kept."));
			switch (Buttons("confirm", { { Tr("Abandon"), false }, { Tr("Keep going"), true } }, W * 0.5f, y0 + S(92))) {
			case 0: Post(Act::AbandonYes); break;
			case 1: Post(Act::AbandonNo); break;
			default: break;
			}
			ImGui::End();
		}

		// ---- the result card (the preview's #card)
		void ResultCard(float W, float H)
		{
			const auto&  c = g_card;
			const double t = g_clock - g_phaseAt;
			const float  a = static_cast<float>(Clamp(t / 0.6)), rise = S(18) * (1.0f - a);
			const int    qi = c.qi;
			const auto [v0, v1] = Values(qi);
			const bool weap = g_job.weapon;
			const int  rows = weap ? 6 : 5;
			const float rowH = F.g15->FontSize * 1.45f + S(8) + S(8);
			const float h = S(28) + F.g18->FontSize * 1.45f + F.g46->FontSize * 1.05f + S(24) + F.g18->FontSize * 1.45f + S(6) + F.g15->FontSize + S(10) + S(12) + F.g16->FontSize * 1.45f +
			                S(8) + F.g21->FontSize * 1.45f + S(14) + rowH * ((rows + 1) / 2) + S(18) + S(46) + S(30);
			const float y0 = H * 0.5f - h * 0.5f + rise;
			BeginArea("##res", ImVec2(0, y0), ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + h));
			float y = y0 + S(28);
			RichC(dl, F.g18, W * 0.5f, y, Alpha(kDimC, a), Alpha(kDimC, a), Tr("Enchanted by hand"), false);
			y += F.g18->FontSize * 1.45f;
			{
				const std::string tt = Upper(g_job.name), q = " (" + Tr(hn::kQualities[qi].name) + ")";
				const float       w = Measure(F.g46, tt, 0.09f) + TW(F.g46, q);
				const float       x = W * 0.5f - w * 0.5f;
				Text(dl, F.g46, ImVec2(x, y), Alpha(kInkC, a), tt, 0.09f);
				dl->AddText(F.g46, F.g46->FontSize, ImVec2(x + Measure(F.g46, tt, 0.09f), y), Alpha(UiLook::g.bright, a), q.c_str());
			}
			y += F.g46->FontSize * 1.05f + S(12);
			Ornament(dl, W * 0.5f, y, (std::min)(S(520), W * 0.8f));
			y += S(12);
			{
				std::string eff = EffectLine(v0, v1, true, qi);
				if (weap) {
					eff += TrF(" \xc2\xb7 {} charge", Charge1());
				}
				const int   m = Bonus(qi);
				const ImU32 em = v1 == v0 ? kInkC : m > 0 ? kOk : kBad;
				RichC(dl, F.g18, W * 0.5f, y, Alpha(kDimC, a), Alpha(em, a), eff, false);
			}
			y += F.g18->FontSize * 1.45f + S(6);
			// the ladder
			{
				std::vector<std::string> names;
				float                    tw = 0;
				for (int i = 0; i < 5; ++i) {
					const int m = Bonus(i);
					names.push_back(Tr(hn::kQualities[i].name) + (m ? fmt::format(" {}{}%", m > 0 ? "+" : "", m) : ""));
					tw += TW(F.g15, names.back()) + S(18) + S(4);
				}
				float x = W * 0.5f - (tw - S(4)) * 0.5f;
				for (int i = 0; i < 5; ++i) {
					const float bw = TW(F.g15, names[i]) + S(18), bh = F.g15->FontSize + S(4);
					const bool  hit = i == qi;
					ImU32 ctc = hit ? Alpha(IM_COL32(255, 255, 255, 255), a) : Alpha(kDimC, a);
					if (!UiLook::Chip(dl, ImVec2(x, y), ImVec2(x + bw, y + bh), hit, S(1), a, ctc, kDimC)) {
						if (hit) {
							dl->AddRectFilled(ImVec2(x, y), ImVec2(x + bw, y + bh), IM_COL32(255, 179, 90, static_cast<int>(36 * a)));
						}
						dl->AddRect(ImVec2(x, y), ImVec2(x + bw, y + bh), hit ? Alpha(kEmber, a) : IM_COL32(255, 255, 255, static_cast<int>(31 * a)));
					}
					dl->AddText(F.g15, F.g15->FontSize, ImVec2(x + S(9), y + S(2)), ctc, names[i].c_str());
					x += bw + S(4);
				}
			}
			y += F.g15->FontSize + S(10) + S(12);
			RichC(dl, F.g16, W * 0.5f, y, Alpha(UiLook::g.soft, a), Alpha(UiLook::g.bright, a),
				TrF("Overall <b>{}%</b> \xc2\xb7 70% Fine \xc2\xb7 85% Superb \xc2\xb7 94% Flawless \xc2\xb7 under 45% Flawed", static_cast<int>(std::round(c.ov * 100))), false);
			y += F.g16->FontSize * 1.45f + S(8);
			RichC(dl, F.g21, W * 0.5f, y, Alpha(kInkC, a), Alpha(kInkC, a), Tr(kVerdicts[qi]), false);
			y += F.g21->FontSize * 1.45f + S(14);
			// the stats: two columns of bars
			{
				struct Row
				{
					std::string n;
					double      v;
					ImU32       c;
				};
				std::vector<Row> rs = { { Tr("Rune drawn"), c.s.rune, kLegend }, { Tr("Steady hand"), c.s.steady, kInkC }, { Tr("Soul kept pure"), c.s.purity, kOk },
					{ Tr("Tempered"), c.s.binding, Col(ECol()) }, { Tr("Gems aligned"), c.s.drawn, Col(GCol()) } };
				if (weap) {
					rs.push_back({ Tr("Soul left (charge)"), c.left, kEmber });
				}
				const float cw = (std::min)(S(240), (W * 0.9f - S(30)) * 0.5f), gx = W * 0.5f - (cw * 2 + S(30)) * 0.5f;
				for (std::size_t i = 0; i < rs.size(); ++i) {
					Bar(dl, gx + (i % 2) * (cw + S(30)), y + (i / 2) * rowH, cw, rs[i].n, rs[i].v * a, rs[i].c, a);
				}
				y += rowH * ((rs.size() + 1) / 2) + S(18) - S(8);
			}
			switch (Buttons("res", { { Tr("Enchant another"), true }, { Tr("Finished"), false } }, W * 0.5f, y)) {
			case 0:
			case 1: Post(Act::Done); break;
			default: break;
			}
			ImGui::End();
		}

		void Crosshair()
		{
			if (Overlay::GameCursorShown()) {
				return;
			}
			auto*        dl = ImGui::GetForegroundDrawList();
			const ImVec2 c(static_cast<float>(g_mx), static_cast<float>(g_my));
			const float  r = S(9), g = S(3);
			for (const ImU32 col : { IM_COL32(0, 0, 0, 150), IM_COL32(241, 238, 232, 230) }) {
				const float th = col == IM_COL32(0, 0, 0, 150) ? S(3.2f) : S(1.4f);
				dl->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x - g, c.y), col, th);
				dl->AddLine(ImVec2(c.x + g, c.y), ImVec2(c.x + r, c.y), col, th);
				dl->AddLine(ImVec2(c.x, c.y - r), ImVec2(c.x, c.y - g), col, th);
				dl->AddLine(ImVec2(c.x, c.y + g), ImVec2(c.x, c.y + r), col, th);
			}
		}
	}

	void OnDataLoaded()
	{
		Scene::Register();
		std::vector<std::string> pre{ kEnchanterModel };
		for (const char* g : kGemModels) {
			pre.emplace_back(g);
		}
		Scene::Preload(pre);
		static MenuWatch s_watch;
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_watch);
		}
		spdlog::info("{} glyphs ready", hn::GlyphCount());
	}

	void OnGameLoaded()
	{
		std::lock_guard lk(g_mtx);
		if (Scene::IsOpen()) {
			CloseWork();
		}
		g_atBench = false;
	}

	void Tick(float a_dt)
	{
		std::lock_guard lk(g_mtx);
		const double    dt = std::clamp(static_cast<double>(a_dt), 0.001, 0.05);
		const bool      paused = g_phase != Phase::Idle && (SteamOverlay::Open() || !Overlay::GameFocused());
		Audio::SetPaused(paused);
		Overlay::RumbleTick();
		if (paused) {
			Overlay::TakePresses();
			Overlay::TakeKeys();  // (typed into the Steam overlay, not here: a chat's Enter would answer a card once it closed)
			g_lmb = false;
			return;
		}
		g_clock += dt;
		ProcessActs();
		if (g_phase == Phase::Idle) {
			return;
		}
		if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->IsInCombat() && g_phase != Phase::Result) {
			spdlog::info("In combat: left the enchanter, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage(Tr("You're in a fight: the enchanter's own enchantment is kept.").c_str());
			CloseWork();
			return;
		}
		static double s_undrawn = 0.0;
		s_undrawn = Overlay::SecondsSinceDrawn() > 1.0f ? s_undrawn + dt : 0.0;
		if (s_undrawn > 6.0) {
			s_undrawn = 0.0;
			spdlog::error("The enchanter couldn't draw for 6 s: closed, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthenchant couldn't draw the enchanter here, so the game's own enchantment was kept. See Hearthenchant.log.").c_str());
			CloseWork();
			return;
		}
		// the log: how the props stand, each second for the first few, and once a phase changes
		{
			static double s_next = 0.0;
			static Phase  s_was = Phase::Idle;
			if (g_clock < 0.05) {
				s_next = 0.0;
			}
			if ((g_clock >= s_next && g_clock < 8.0) || g_phase != s_was) {
				s_next = std::floor(g_clock) + 1.0;
				s_was = g_phase;
				spdlog::info("[{:.1f} s, phase {}] item fit {}, scale {:.2f}, rune at z {:.1f} (R {:.1f}); camera ({:.0f}, {:.0f}, {:.0f}) at ({:.0f}, {:.0f}, {:.0f})", g_clock,
					static_cast<int>(g_phase), P.itemFit, P.itemScale, g_lay.zr, g_lay.R, g_cam.eye.x, g_cam.eye.y, g_cam.eye.z, g_cam.target.x, g_cam.target.y, g_cam.target.z);
				spdlog::info("  item:  {}", Scene::Describe(P.item));
				if (P.item >= 0) {
					spdlog::info("         {}", Scene::WhyNotDrawn(P.item));
				}
				spdlog::info("  bench: {}", Scene::Describe(P.bench));
				spdlog::info("  gem:   {}", Scene::Describe(P.gems[0]));
			}
		}
		// the sounds set for later (a bell's second note)
		for (auto it = g_later.begin(); it != g_later.end();) {
			if (g_clock >= it->at) {
				Audio::Play({ it->name, it->vol, it->pitch });
				it = g_later.erase(it);
			} else {
				++it;
			}
		}
		if (g_phase == Phase::Loading) {
			g_loadT += dt;
			Overlay::TakePresses();
			Overlay::TakeKeys();
			const bool itemIn = P.item < 0 || P.itemFit, gemIn = P.gems[0] < 0 || P.gemFit, benchIn = P.bench < 0 || P.benchFit;
			if ((itemIn && gemIn && benchIn && g_loadT > 0.25) || g_loadT > 3.0) {
				if (!benchIn) {
					Scene::Hide(P.bench, false);  // (never measured: as it comes)
				}
				if (!itemIn) {
					spdlog::warn("{}: its mesh hasn't said how big it is yet: left where it is", g_job.name);
				}
				if (Config::Get().ask) {
					g_phase = Phase::Ask;
					g_phaseAt = g_clock;
				} else {
					StartRun();
				}
			}
			Look(dt);
			return;
		}
		HandleInput();
		if (g_phase == Phase::Working && g_run && !g_confirm) {
			const bool down = g_lmb || Overlay::KeyHeld(0x39);
			// fixed small steps, the pointer swept between frames, so a slow frame rate plays the same
			static hn::P2 s_last{};
			const hn::P2  u1 = g_mu;
			const hn::P2  u0 = g_run->clock > 0 ? s_last : u1;
			const int     n = std::max(1, static_cast<int>(std::ceil(dt / 0.0167)));
			for (int i = 1; i <= n; ++i) {
				const double k = static_cast<double>(i) / n;
				g_run->Step(dt / n, { u0.x + (u1.x - u0.x) * k, u0.y + (u1.y - u0.y) * k }, g_onTable, down);
				Events();
				Flourish(dt / n);
			}
			s_last = u1;
			g_msgT -= dt;
			StepParts(dt);
			if (g_run->phase == hn::Phase::Done) {
				Finish();
			}
		} else {
			StepParts(dt);
		}
		SoulLoop();
		Look(dt);
	}

	void Abort()
	{
		// (called on the main thread after a caught crash: if the lock is somehow still held there, taking it again
		// would throw and take the game down with it, so close anyway)
		std::unique_lock lk(g_mtx, std::defer_lock);
		try {
			lk.lock();
		} catch (const std::system_error&) {
			spdlog::warn("The enchanter's lock was still held after a crash: closing it anyway");
		}
		spdlog::error("The enchanter hit a problem and was closed; the game's own enchantment is kept");
		CloseWork();
	}

	void SetupUi(float a_screenH) { Ui::Setup(a_screenH); }

	void DrawUi()
	{
		std::lock_guard lk(g_mtx);
		if (!Scene::IsOpen() || g_phase == Phase::Idle) {
			return;
		}
		Ui::LoadArt();
		ApplyLook();
		auto& io = ImGui::GetIO();
		io.MouseDrawCursor = false;
		const float W = io.DisplaySize.x, H = io.DisplaySize.y;
		switch (g_phase) {
		case Phase::Loading:
			TextC(ImGui::GetBackgroundDrawList(), F.g16, W * 0.5f, H - S(40), kDimC, Tr("Loading the enchanter..."));
			break;
		case Phase::Ask:
			AskCard(W, H);
			break;
		case Phase::Working:
			if (g_run) {
				Gauge(W, H);
				Panel(W, H);
				Keys(W, H);
			}
			if (g_confirm) {
				ConfirmBox(W, H);
			}
			break;
		case Phase::Result:
			ResultCard(W, H);
			break;
		default:
			break;
		}
		if (g_phase == Phase::Working && !g_confirm) {
			if (g_hover >= 0) {
				Ui::Cursor(UiLook::g.cursor);
			} else {
				Crosshair();
			}
		} else if (!Overlay::GameCursorShown()) {
			Ui::Cursor(UiLook::g.cursor);
		}
	}
}
