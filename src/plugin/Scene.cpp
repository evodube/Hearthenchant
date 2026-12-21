// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Scene.h"

#include "Config.h"
#include "Enchant.h"
#include "Overlay.h"

namespace Scene
{
	namespace
	{
		constexpr std::string_view kMenuName = "HearthenchantMenu";

		struct Prop
		{
			RE::NiPointer<RE::NiAVObject> node;
			std::string                   model;
			Look                          look;
			float                         scale3[3]{ 1, 1, 1 };
			float                         world3[3]{ 1, 1, 1 };
			bool                          used = false, placed = false, hidden = false;
			bool                          measured = false, asked = false;
			int                           tries = 0;  // frames spent waiting for its measurement
			hb::Vec3                      bmin, bmax;
			std::vector<hb::Vec3>         pts;  // its vertices in its own space (some of them), as measured
			int                           flatIndex = -1;  // its flattest shape, when it has more than one
			hb::Vec3                      fmin, fmax;
			ID3D11ShaderResourceView*     skin = nullptr;
			struct Swap
			{
				std::string shape, diffuse, normal;
				int         index = -1;
			};
			std::vector<Swap> swaps;
			std::vector<std::string> hideShapes;
			std::vector<ShapeBox>    shapeBoxes;  // each part's box, as last measured
			int                      topState = 0;  // its highest point: 0 not asked, 1 asked, 2 known, 3 never came
			hb::Vec3                 top;
			int                      topTries = 0;
			int                      wickState = 0;  // its candles' tops: 0 not yet, 2 known, 3 never came
			int                      wickTries = 0;
			std::vector<hb::Vec3>    wicks;
			std::vector<std::string> keepShapes;  // (when set: only the shapes whose names hold one of these)
			// One part of a mesh split by its pieces (1 the bowl, 2 the pestle; 0 the whole): our own index buffers
			// for each shape, holding only that part's triangles
			int part = 0;
			int partState = 0;
			int drawn = 0;  // how many of its parts went to be drawn last frame
			bool relaxed = false;  // drawn with its hidden parts, and parts with an effect shader (a plant that showed nothing)  // 0 working on it, 1 split, 2 couldn't be split, 3 split but the bowl has a hole
			std::vector<std::tuple<int, ::ID3D11Buffer*, std::uint32_t>> partIb;  // shape index, its buffer, its index count

			// skinned (a bow): each skinned shape read back, its bones, and the pose it's drawn in
			struct Xf
			{
				float r[9]{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
				float t[3]{};
				float s = 1.0f;
			};
			struct SkinShape
			{
				int                                               shapeIndex = -1;
				std::uint64_t                                     gid = 0, desc = 0;
				std::vector<std::uint64_t>                        moreGids;  // the other partitions' triangles
				std::uint32_t                                     stride = 0, vertexCount = 0;
				bool                                              full = true;
				std::vector<std::uint8_t>                         raw;
				std::vector<std::uint16_t>                        idx;
				std::shared_ptr<const std::vector<std::uint16_t>> kept;
				std::vector<std::array<int, 4>>                   bi;  // up to four bones each (the prop's bone index; -1 none)
				std::vector<std::array<float, 4>>                 bw;
				std::vector<float>                                P, N, T, B;  // bind, in the prop's own space
			};
			std::vector<SkinShape>        skins;
			int                           skinState = 0;  // 0 not asked, 1 reading back, 2 ready, 3 none
			int                           skinTries = 0;
			std::vector<RE::NiAVObject*>  bones;
			std::vector<int>              boneParent;
			std::vector<Xf>               boneBind;   // in the prop's own space
			std::vector<Xf>               boneLocal;  // local to the parent bone (or the prop's own space)
			std::vector<Xf>               pose;       // as asked (empty: as loaded)
			std::vector<int>              dropBones;
		};

		// ---- skinned meshes: read back, then bent on the CPU each frame (a bow's limbs)
		using Xf = Prop::Xf;
		Xf XfOf(const RE::NiTransform& a_t)
		{
			Xf x;
			for (int i = 0; i < 3; ++i) {
				for (int j = 0; j < 3; ++j) {
					x.r[i * 3 + j] = a_t.rotate.entry[i][j];
				}
			}
			x.t[0] = a_t.translate.x, x.t[1] = a_t.translate.y, x.t[2] = a_t.translate.z;
			x.s = a_t.scale != 0.0f ? a_t.scale : 1.0f;
			return x;
		}
		Xf Mul(const Xf& a, const Xf& b)  // a after b
		{
			Xf o;
			for (int i = 0; i < 3; ++i) {
				for (int j = 0; j < 3; ++j) {
					o.r[i * 3 + j] = a.r[i * 3] * b.r[j] + a.r[i * 3 + 1] * b.r[3 + j] + a.r[i * 3 + 2] * b.r[6 + j];
				}
				o.t[i] = (a.r[i * 3] * b.t[0] + a.r[i * 3 + 1] * b.t[1] + a.r[i * 3 + 2] * b.t[2]) * a.s + a.t[i];
			}
			o.s = a.s * b.s;
			return o;
		}
		Xf Inv(const Xf& a)
		{
			Xf o;
			o.s = 1.0f / a.s;
			for (int i = 0; i < 3; ++i) {
				for (int j = 0; j < 3; ++j) {
					o.r[i * 3 + j] = a.r[j * 3 + i];
				}
			}
			for (int i = 0; i < 3; ++i) {
				o.t[i] = -(o.r[i * 3] * a.t[0] + o.r[i * 3 + 1] * a.t[1] + o.r[i * 3 + 2] * a.t[2]) * o.s;
			}
			return o;
		}
		void Apply(const Xf& a, const float* v, float* out)  // a point
		{
			for (int i = 0; i < 3; ++i) {
				out[i] = (a.r[i * 3] * v[0] + a.r[i * 3 + 1] * v[1] + a.r[i * 3 + 2] * v[2]) * a.s + a.t[i];
			}
		}
		float HalfF(std::uint16_t h)
		{
			const std::uint32_t s = (h >> 15) & 1, e = (h >> 10) & 0x1F, m = h & 0x3FF;
			float               v = e == 0 ? std::ldexp(static_cast<float>(m), -24) : e == 31 ? 65504.0f : std::ldexp(static_cast<float>(m | 0x400), static_cast<int>(e) - 25);
			return s ? -v : v;
		}
		std::uint16_t ToHalf(float f)
		{
			std::uint32_t x;
			std::memcpy(&x, &f, 4);
			const std::uint32_t s = (x >> 16) & 0x8000;
			int                 e = static_cast<int>((x >> 23) & 0xFF) - 127 + 15;
			std::uint32_t       m = x & 0x7FFFFF;
			if (e <= 0) {
				return static_cast<std::uint16_t>(s);
			}
			if (e >= 31) {
				return static_cast<std::uint16_t>(s | 0x7BFF);
			}
			return static_cast<std::uint16_t>(s | (e << 10) | ((m + 0x1000) >> 13 & 0x3FF));
		}
		// a bone's place in the prop's own space, by its locals up to the prop's root (not the world, which may be stale)
		Xf ModelOf(RE::NiAVObject* a_o, RE::NiAVObject* a_root)
		{
			Xf x;
			for (auto* o = a_o; o && o != a_root; o = o->parent) {
				x = Mul(XfOf(o->local), x);
			}
			return x;
		}

		// The shape's vertices bent by the pose (or as loaded), in its own layout: positions, normals and tangents moved
		std::shared_ptr<const std::vector<std::uint8_t>> SkinVerts(const Prop& a_p, const Prop::SkinShape& a_s)
		{
			auto out = std::make_shared<std::vector<std::uint8_t>>(a_s.raw);
			const std::size_t nb = a_p.bones.size();
			std::vector<Xf>   D(nb);
			const bool        posed = a_p.pose.size() == nb;
			for (std::size_t b = 0; b < nb; ++b) {
				D[b] = posed ? Mul(a_p.pose[b], Inv(a_p.boneBind[b])) : Xf{};
			}
			const UINT po = static_cast<UINT>((a_s.desc >> 2) & 0x3C), no = static_cast<UINT>((a_s.desc >> 14) & 0x3C), to = static_cast<UINT>((a_s.desc >> 18) & 0x3C);
			const auto flags = static_cast<std::uint16_t>(a_s.desc >> 44);
			const bool hasN = (flags & 8) != 0, hasT = (flags & 16) != 0;
			auto       enc = [](float v) { return static_cast<std::uint8_t>(std::clamp((v * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f)); };
			for (std::uint32_t k = 0; k < a_s.vertexCount; ++k) {
				float M[12]{}, wsum = 0.0f;
				for (int j = 0; j < 4; ++j) {
					const int b = a_s.bi[k][j];
					const float w = a_s.bw[k][j];
					if (b < 0 || w <= 0.0f || static_cast<std::size_t>(b) >= nb) {
						continue;
					}
					const Xf& d = D[b];
					for (int i = 0; i < 9; ++i) {
						M[i] += d.r[i] * d.s * w;
					}
					for (int i = 0; i < 3; ++i) {
						M[9 + i] += d.t[i] * w;
					}
					wsum += w;
				}
				if (wsum <= 0.0f) {
					M[0] = M[4] = M[8] = 1.0f;
				}
				const float* P = &a_s.P[k * 3];
				float        p[3], n[3], t[3], bt[3];
				for (int i = 0; i < 3; ++i) {
					p[i] = M[i * 3] * P[0] + M[i * 3 + 1] * P[1] + M[i * 3 + 2] * P[2] + M[9 + i];
				}
				auto rot = [&](const float* v, float* o) {
					for (int i = 0; i < 3; ++i) {
						o[i] = M[i * 3] * v[0] + M[i * 3 + 1] * v[1] + M[i * 3 + 2] * v[2];
					}
					const float l = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
					if (l > 1e-6f) {
						o[0] /= l, o[1] /= l, o[2] /= l;
					}
				};
				rot(&a_s.N[k * 3], n);
				rot(&a_s.T[k * 3], t);
				rot(&a_s.B[k * 3], bt);
				auto* v = out->data() + static_cast<std::size_t>(k) * a_s.stride;
				if (a_s.full) {
					std::memcpy(v + po, p, 12);
					std::memcpy(v + po + 12, &bt[0], 4);
				} else {
					const std::uint16_t h[4] = { ToHalf(p[0]), ToHalf(p[1]), ToHalf(p[2]), ToHalf(bt[0]) };
					std::memcpy(v + po, h, 8);
				}
				if (hasN) {
					v[no] = enc(n[0]), v[no + 1] = enc(n[1]), v[no + 2] = enc(n[2]), v[no + 3] = enc(bt[1]);
				}
				if (hasT) {
					v[to] = enc(t[0]), v[to + 1] = enc(t[1]), v[to + 2] = enc(t[2]), v[to + 3] = enc(bt[2]);
				}
			}
			return out;
		}

		bool LeftOut(const Prop& a_p, RE::BSGeometry* a_geo)
		{
			if ((a_p.hideShapes.empty() && a_p.keepShapes.empty()) || !a_geo) {
				return false;
			}
			std::string n = a_geo->name.c_str() ? a_geo->name.c_str() : "";
			if (!a_p.hideShapes.empty()) {  // (and its parents': a weapon's scabbard hangs under a node of its own)
				for (auto* o = a_geo->parent; o && o != a_p.node.get(); o = o->parent) {
					n += "|";
					n += o->name.c_str() ? o->name.c_str() : "";
				}
				// and its texture: a scabbard isn't always named one, but it wears a scabbard's texture (as the preview left them out)
				auto* prop = a_geo->GetGeometryRuntimeData().shaderProperty.get();
				auto* lit = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
				auto* mat = lit ? static_cast<RE::BSLightingShaderMaterialBase*>(lit->material) : nullptr;
				auto* set = mat ? mat->textureSet.get() : nullptr;
				if (const char* tp = set ? set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse) : nullptr; tp && *tp) {
					n += "|tex:";
					n += tp;
				}
			}
			std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (!a_p.keepShapes.empty()) {
				bool keep = false;
				for (const auto& w : a_p.keepShapes) {
					keep |= n.find(w) != std::string::npos;
				}
				if (!keep) {
					return true;
				}
			}
			for (const auto& w : a_p.hideShapes) {
				if (n.find(w) != std::string::npos) {
					return true;
				}
			}
			return false;
		}

		std::vector<Prop>             g_props;
		RE::NiPointer<RE::NiNode>     g_root;
		std::unordered_map<std::string, RE::NiPointer<RE::NiTexture>> g_texCache;
		std::vector<Render3D::Sprite> g_sprites;
		std::vector<Render3D::FxVert> g_fxMax, g_fxAdd;
		ID3D11ShaderResourceView*     g_fxTex[4]{};
		float                         g_fxGain[2]{ 0.8f, 1.2f };
		float                         g_bloom = 0.0f, g_exposure = 1.1f;
		bool                          g_previewTone = false;
		std::vector<Render3D::Item>   g_meshes;
		float                         g_fireCol[3]{ 1.0f, 0.44f, 0.13f };
		float                         g_fireReach = 0.0f;
		Render3D::Frame               g_place;  // (own: a place of its own)
		bool                          g_open = false, g_shown = false;
		std::chrono::steady_clock::time_point g_shownAt{};

		// the camera: where it looks, how far, eased toward what's asked
		hb::Vec3 g_camAt{ 0, -1, 0 }, g_camWant{ 0, -1, 0 };
		float    g_camDist = 90.0f, g_camDistWant = 90.0f;
		float    g_vp[16]{};
		float    g_eye[3]{}, g_right[3]{ 1, 0, 0 }, g_up[3]{ 0, 0, 1 }, g_fwd[3]{ 0, 1, 0 };
		float    g_screenW = 1920.0f, g_screenH = 1080.0f;
		float    g_th = 0.34f;  // tan(half the vertical field of view)
		bool     g_placed = false;
		// a free camera (the grindstone's): an eye and what it looks at, eased; off: the tilted one above
		bool     g_free = false;
		float    g_shadow[5]{ 0, 0, 0, 44, 30 };  // where the key light's shadows are cast: middle, half its width and depth
		hb::Vec3 g_eyeAt, g_eyeWant, g_lookAt, g_lookWant;
		float    g_fov = 38.0f, g_fovWant = 38.0f;

		hb::Vec3 g_firePos{ 18, 3, 3 };
		hb::Vec3 g_hazePos{};
		float    g_haze = 0.0f;
		float    g_fireHeat = 0.0f;

		// the game's own sounds (the fire, the bard, the wind) keep playing while it's paused: hush them in the lab.
		// The volumes they're given back are the ones they had before the lab: a category set back fades up, so one
		// read again soon after (the lab opened again within moments, brewing several in a row) is still on its way up
		// and would keep the game quieter each time.
		std::vector<std::pair<RE::BGSSoundCategory*, float>> g_hushed;
		std::unordered_map<RE::BGSSoundCategory*, float>      g_before;  // (each category's volume before the lab)
		std::chrono::steady_clock::time_point                 g_unhushedAt{};
		void HushGame(bool a_hush)
		{
			if (!a_hush) {
				for (auto& [cat, vol] : g_hushed) {
					cat->SetCategoryVolume(vol);
				}
				if (!g_hushed.empty()) {
					g_unhushedAt = std::chrono::steady_clock::now();
				}
				g_hushed.clear();
				return;
			}
			if (!g_hushed.empty()) {
				return;
			}
			const bool soon = g_unhushedAt.time_since_epoch().count() != 0 && std::chrono::steady_clock::now() - g_unhushedAt < std::chrono::seconds(8);
			if (auto* dh = RE::TESDataHandler::GetSingleton()) {
				for (auto* cat : dh->GetFormArray<RE::BGSSoundCategory>()) {
					if (cat && !cat->parentCategory) {
						const float now = cat->GetCategoryVolume();
						auto        it = g_before.find(cat);
						// read afresh, unless it's still fading back up from the last time (or reads as silent)
						if (it == g_before.end() || (!soon && now > 0.001f)) {
							g_before[cat] = now;
						}
						g_hushed.emplace_back(cat, g_before[cat]);
						cat->SetCategoryVolume(0.0f);
					}
				}
			}
		}

		RE::NiPointer<RE::NiAVObject> Instance(const std::string& a_path)
		{
			RE::NiPointer<RE::NiNode>         node;
			RE::BSModelDB::DBTraits::ArgsType args{};
			const auto                        err = RE::BSModelDB::Demand(a_path.c_str(), node, args);
			if (!node) {
				spdlog::warn("Could not load mesh {} (error {})", a_path, static_cast<int>(err));
				return nullptr;
			}
			// each prop needs its own copy: the database hands out one shared node per file
			RE::NiPointer<RE::NiAVObject> copy(static_cast<RE::NiAVObject*>(node->Clone()));
			// the game's meshes carry physics bodies; ours are moved by hand
			RE::BSVisit::TraverseScenegraphObjects(copy.get(), [](RE::NiAVObject* a_obj) {
				if (a_obj) {
					a_obj->collisionObject.reset();
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			return copy;
		}

		RE::NiMatrix3 FromQuat(const hb::Quat& q)
		{
			RE::NiMatrix3 m;
			const double  w = q.w, x = q.x, y = q.y, z = q.z;
			m.entry[0][0] = static_cast<float>(1 - 2 * (y * y + z * z));
			m.entry[0][1] = static_cast<float>(2 * (x * y - w * z));
			m.entry[0][2] = static_cast<float>(2 * (x * z + w * y));
			m.entry[1][0] = static_cast<float>(2 * (x * y + w * z));
			m.entry[1][1] = static_cast<float>(1 - 2 * (x * x + z * z));
			m.entry[1][2] = static_cast<float>(2 * (y * z - w * x));
			m.entry[2][0] = static_cast<float>(2 * (x * z - w * y));
			m.entry[2][1] = static_cast<float>(2 * (y * z + w * x));
			m.entry[2][2] = static_cast<float>(1 - 2 * (x * x + y * y));
			return m;
		}

		ID3D11ShaderResourceView* SrvOf(RE::NiSourceTexture* a_tex)
		{
			// the renderer's texture record is laid out as NiTexture::RendererData (texture, -, view)
			auto* rt = a_tex ? reinterpret_cast<RE::NiTexture::RendererData*>(a_tex->rendererTexture) : nullptr;
			return rt ? reinterpret_cast<::ID3D11ShaderResourceView*>(rt->resourceView) : nullptr;
		}
		ID3D11ShaderResourceView* SrvOfPath(const char* a_path)
		{
			if (!a_path || !*a_path) {
				return nullptr;
			}
			auto it = g_texCache.find(a_path);
			if (it == g_texCache.end()) {
				RE::NiPointer<RE::NiTexture> tex;
				RE::BSShaderManager::GetTexture(a_path, true, tex, false);
				it = g_texCache.emplace(a_path, tex).first;
			}
			auto* src = it->second ? netimmerse_cast<RE::NiSourceTexture*>(it->second.get()) : nullptr;
			return SrvOf(src);
		}

		bool Visible(RE::NiAVObject* a_obj, RE::NiAVObject* a_top)
		{
			for (auto* o = a_obj; o; o = o->parent) {
				if (o->GetFlags().any(RE::NiAVObject::Flag::kHidden)) {
					return false;
				}
				if (o == a_top) {
					break;
				}
			}
			return true;
		}

		// The geometry's place relative to its prop's root (to measure the prop in its own space)
		void Relative(const RE::NiTransform& a_root, const RE::NiTransform& a_geo, float (&a_rot)[9], float (&a_pos)[3], float& a_scale)
		{
			const RE::NiMatrix3 rt = a_root.rotate.Transpose();
			const RE::NiMatrix3 r = rt * a_geo.rotate;
			const float         rs = a_root.scale != 0.0f ? a_root.scale : 1.0f;
			const RE::NiPoint3  d = a_geo.translate - a_root.translate;
			for (int i = 0; i < 3; ++i) {
				for (int j = 0; j < 3; ++j) {
					a_rot[i * 3 + j] = r.entry[i][j];
				}
				a_pos[i] = (rt.entry[i][0] * d.x + rt.entry[i][1] * d.y + rt.entry[i][2] * d.z) / rs;
			}
			a_scale = a_geo.scale / rs;
		}

		// Collects a prop's measured geometries into its own-space bounds, once every one is in
		// A shape's buffers: its own, or for a skinned one (some of the game's meat) its skin partition's - drawn as
		// it was modelled, unposed
		struct Buffers
		{
			::ID3D11Buffer* vb = nullptr;
			::ID3D11Buffer* ib = nullptr;
			std::uint64_t   desc = 0;
			std::uint32_t   indexCount = 0, vertexCount = 0;
			const std::uint8_t*  rawV = nullptr;  // the game's own copies in memory (when it keeps them)
			const std::uint16_t* rawI = nullptr;
		};
		bool BuffersOf(RE::BSGeometry* a_geo, Buffers& a_out)
		{
			auto* tri = a_geo ? a_geo->AsTriShape() : nullptr;
			if (!tri) {
				return false;
			}
			auto& gd = a_geo->GetGeometryRuntimeData();
			if (auto* rd = gd.rendererData; rd && rd->vertexBuffer && rd->indexBuffer) {
				a_out.vb = reinterpret_cast<::ID3D11Buffer*>(rd->vertexBuffer);
				a_out.ib = reinterpret_cast<::ID3D11Buffer*>(rd->indexBuffer);
				std::memcpy(&a_out.desc, &rd->vertexDesc, sizeof(a_out.desc));
				a_out.rawV = rd->rawVertexData;
				a_out.rawI = rd->rawIndexData;
				a_out.indexCount = static_cast<std::uint32_t>(tri->GetTrishapeRuntimeData().triangleCount) * 3;
				a_out.vertexCount = tri->GetTrishapeRuntimeData().vertexCount;
				return true;
			}
			auto* skin = gd.skinInstance.get();
			auto* part = skin ? skin->skinPartition.get() : nullptr;
			if (!part || part->numPartitions == 0) {
				return false;
			}
			const auto& p0 = part->partitions[0];
			auto*       bd = p0.buffData;
			if (!bd || !bd->vertexBuffer || !bd->indexBuffer) {
				return false;
			}
			a_out.vb = reinterpret_cast<::ID3D11Buffer*>(bd->vertexBuffer);
			a_out.ib = reinterpret_cast<::ID3D11Buffer*>(bd->indexBuffer);
			std::memcpy(&a_out.desc, &bd->vertexDesc, sizeof(a_out.desc));
			a_out.rawV = bd->rawVertexData;
			a_out.rawI = bd->rawIndexData;
			a_out.indexCount = static_cast<std::uint32_t>(p0.triangles) * 3;
			a_out.vertexCount = part->vertexCount;
			return true;
		}

		struct Vec3d
		{
			double x = 0, y = 0, z = 0;
			Vec3d operator+(const Vec3d& o) const { return { x + o.x, y + o.y, z + o.z }; }
			Vec3d operator*(double k) const { return { x * k, y * k, z * k }; }
		};
		std::function<double(const std::array<float, 3>&)> g_axisDist;

		// Splits a mesh into a bowl and a pestle: its triangles in connected pieces (welded by position, across all its
		// shapes, in the mesh's own space), the widest piece the bowl, the long thin pieces the pestle. Then checks the
		// bowl for a hole where the pestle was (open edges low down inside the pestle's bounds): a modeller may have
		// left out the faces the pestle hid.
		void TrySplit(Prop& a_p)
		{
			if (a_p.measured || a_p.partState == 2 || !a_p.node) {
				return;
			}
			struct Shape
			{
				int                        index;
				std::vector<float>         pos;  // in the mesh's space
				std::vector<std::uint16_t> idx;
			};
			std::vector<Shape> shapes;
			bool               all = true;
			int                index = -1;
			RE::BSVisit::TraverseScenegraphGeometries(a_p.node.get(), [&](RE::BSGeometry* a_geo) {
				++index;
				Buffers bufs;
				if (!BuffersOf(a_geo, bufs) || !Visible(a_geo, a_p.node.get())) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const auto id = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
				Shape sh{ index, {}, {} };
				if (!Render3D::GeometryResult(id, sh.pos, sh.idx)) {
					Render3D::RequestGeometry(id, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
					all = false;
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				float rot[9], pos[3], sc;
				Relative(a_p.node->world, a_geo->world, rot, pos, sc);
				for (std::size_t k = 0; k + 2 < sh.pos.size(); k += 3) {
					const float v[3] = { sh.pos[k], sh.pos[k + 1], sh.pos[k + 2] };
					for (int i = 0; i < 3; ++i) {
						sh.pos[k + i] = (rot[i * 3] * v[0] + rot[i * 3 + 1] * v[1] + rot[i * 3 + 2] * v[2]) * sc + pos[i];
					}
				}
				shapes.push_back(std::move(sh));
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			if (!all || shapes.empty()) {
				if (++a_p.tries > 120) {
					a_p.partState = 2;
					spdlog::warn("Split {}: its triangles never came back from the graphics card", a_p.model);
				}
				return;
			}
			// every vertex, welded by position; each triangle joins its three
			std::vector<std::size_t> base;
			std::size_t              total = 0;
			for (const auto& sh : shapes) {
				base.push_back(total);
				total += sh.pos.size() / 3;
			}
			std::vector<int>                         weld(total);
			std::unordered_map<std::uint64_t, int>   keys;
			std::vector<std::array<float, 3>>        wpos;
			for (std::size_t s2 = 0; s2 < shapes.size(); ++s2) {
				const auto& sh = shapes[s2];
				for (std::size_t v = 0; v < sh.pos.size() / 3; ++v) {
					const auto q = [&](int i) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(sh.pos[v * 3 + i] * 200.0f)) & 0x1FFFFF); };
					const std::uint64_t key = q(0) | (q(1) << 21) | (q(2) << 42);
					auto [it, fresh] = keys.try_emplace(key, static_cast<int>(wpos.size()));
					if (fresh) {
						wpos.push_back({ sh.pos[v * 3], sh.pos[v * 3 + 1], sh.pos[v * 3 + 2] });
					}
					weld[base[s2] + v] = it->second;
				}
			}
			std::vector<int> parent(wpos.size());
			for (std::size_t i = 0; i < parent.size(); ++i) {
				parent[i] = static_cast<int>(i);
			}
			std::function<int(int)> find = [&](int x) {
				while (parent[x] != x) {
					parent[x] = parent[parent[x]];
					x = parent[x];
				}
				return x;
			};
			auto tri = [&](std::size_t s2, std::size_t t, int k) {
				const auto v = shapes[s2].idx[t * 3 + k];
				return v < shapes[s2].pos.size() / 3 ? weld[base[s2] + v] : -1;
			};
			for (std::size_t s2 = 0; s2 < shapes.size(); ++s2) {
				for (std::size_t t = 0; t < shapes[s2].idx.size() / 3; ++t) {
					const int a = tri(s2, t, 0), b = tri(s2, t, 1), c = tri(s2, t, 2);
					if (a < 0 || b < 0 || c < 0) {
						continue;
					}
					parent[find(a)] = find(b);
					parent[find(b)] = find(c);
				}
			}
			// the pieces: their bounds and their triangles
			struct Piece
			{
				hb::Vec3 lo{ 1e9, 1e9, 1e9 }, hi{ -1e9, -1e9, -1e9 };
				int      tris = 0;
				double   d[3]{};  // its sides, longest first
			};
			std::unordered_map<int, Piece> pieces;
			for (std::size_t w = 0; w < wpos.size(); ++w) {
				auto& pc = pieces[find(static_cast<int>(w))];
				const auto& v = wpos[w];
				pc.lo = { (std::min)(pc.lo.x, double(v[0])), (std::min)(pc.lo.y, double(v[1])), (std::min)(pc.lo.z, double(v[2])) };
				pc.hi = { (std::max)(pc.hi.x, double(v[0])), (std::max)(pc.hi.y, double(v[1])), (std::max)(pc.hi.z, double(v[2])) };
			}
			for (std::size_t s2 = 0; s2 < shapes.size(); ++s2) {
				for (std::size_t t = 0; t < shapes[s2].idx.size() / 3; ++t) {
					if (const int a = tri(s2, t, 0); a >= 0) {
						++pieces[find(a)].tris;
					}
				}
			}
			int    bowl = -1;
			double bowlMid = -1.0;
			for (auto& [root, pc] : pieces) {
				double e[3] = { pc.hi.x - pc.lo.x, pc.hi.y - pc.lo.y, pc.hi.z - pc.lo.z };
				std::sort(e, e + 3, std::greater<double>());
				std::copy(e, e + 3, pc.d);
				if (pc.tris > 0 && pc.d[1] > bowlMid) {
					bowlMid = pc.d[1];
					bowl = root;
				}
			}
			std::set<int> pestle;
			hb::Vec3      plo{ 1e9, 1e9, 1e9 }, phi{ -1e9, -1e9, -1e9 };
			for (const auto& [root, pc] : pieces) {
				if (root == bowl || pc.tris == 0 || bowl < 0) {
					continue;
				}
				const double elong = pc.d[0] / (std::max)(pc.d[1], 1e-3);
				if (elong >= 1.8 && pc.d[0] >= 0.4 * pieces[bowl].d[0]) {
					pestle.insert(root);
					plo = { (std::min)(plo.x, pc.lo.x), (std::min)(plo.y, pc.lo.y), (std::min)(plo.z, pc.lo.z) };
					phi = { (std::max)(phi.x, pc.hi.x), (std::max)(phi.y, pc.hi.y), (std::max)(phi.z, pc.hi.z) };
				}
			}
			// No piece of its own: the pestle's welded into the bowl. Find it by its handle instead: what stands up above
			// the bowl (the top fifth of the mesh) is the pestle; its axis (the line those points lie along) runs down
			// into the bowl, and every triangle close round that line is the pestle's.
			bool   byAxis = false;
			Vec3d  axisC, axisD;
			double axisR = 0.0, axisFloor = 0.0;
			if (pestle.empty()) {
				double zmin = 1e9, zmax = -1e9;
				for (const auto& v : wpos) {
					zmin = (std::min)(zmin, double(v[2]));
					zmax = (std::max)(zmax, double(v[2]));
				}
				const double h = zmax - zmin, cut = zmin + 0.8 * h;
				std::vector<Vec3d> top;
				for (const auto& v : wpos) {
					if (v[2] > cut) {
						top.push_back({ v[0], v[1], v[2] });
					}
				}
				if (top.size() >= 8 && h > 1e-3) {
					Vec3d m{};
					for (const auto& p : top) {
						m = m + p;
					}
					m = m * (1.0 / top.size());
					double c[3][3]{};
					for (const auto& p : top) {
						const double d[3] = { p.x - m.x, p.y - m.y, p.z - m.z };
						for (int i = 0; i < 3; ++i) {
							for (int j = 0; j < 3; ++j) {
								c[i][j] += d[i] * d[j];
							}
						}
					}
					// the top's own length is short: lean its axis toward straight up, through the mean of the points
					Vec3d d{ 0, 0, 1 };
					for (int it = 0; it < 40; ++it) {
						Vec3d n{ c[0][0] * d.x + c[0][1] * d.y + c[0][2] * d.z, c[1][0] * d.x + c[1][1] * d.y + c[1][2] * d.z, c[2][0] * d.x + c[2][1] * d.y + c[2][2] * d.z };
						const double l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
						if (l < 1e-12) {
							break;
						}
						d = n * (1.0 / l);
					}
					if (d.z < 0) {
						d = d * -1.0;
					}
					auto dist = [&](const std::array<float, 3>& a_v) {
						const Vec3d  q{ a_v[0] - m.x, a_v[1] - m.y, a_v[2] - m.z };
						const double along = q.x * d.x + q.y * d.y + q.z * d.z;
						const Vec3d  r{ q.x - d.x * along, q.y - d.y * along, q.z - d.z * along };
						return std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
					};
					double r0 = 0.0;
					for (const auto& p : top) {
						r0 = (std::max)(r0, dist({ static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z) }));
					}
					axisC = m;
					axisD = d;
					axisR = r0 * 1.5;  // (its grinding end's wider than its handle)
					axisFloor = zmin + 0.12 * h;
					// the pestle: every triangle wholly inside that round, above the bowl's floor
					int count = 0, total = 0;
					for (std::size_t s2 = 0; s2 < shapes.size(); ++s2) {
						for (std::size_t t = 0; t < shapes[s2].idx.size() / 3; ++t) {
							bool in = true;
							for (int k = 0; k < 3 && in; ++k) {
								const int w = tri(s2, t, k);
								in = w >= 0 && dist(wpos[w]) < axisR && wpos[w][2] > axisFloor;
							}
							count += in;
							++total;
						}
					}
					byAxis = total > 0 && count > total / 20 && count < total * 3 / 5;
					if (byAxis) {
						plo = { 1e9, 1e9, 1e9 };
						phi = { -1e9, -1e9, -1e9 };
						for (const auto& v : wpos) {
							if (dist(v) < axisR && v[2] > axisFloor) {
								plo = { (std::min)(plo.x, double(v[0])), (std::min)(plo.y, double(v[1])), (std::min)(plo.z, double(v[2])) };
								phi = { (std::max)(phi.x, double(v[0])), (std::max)(phi.y, double(v[1])), (std::max)(phi.z, double(v[2])) };
							}
						}
						spdlog::info("Split {}: its pestle is welded to its bowl: taken by its axis ({} of {} triangles)", a_p.model, count, total);
					}
					auto distTo = dist;
					g_axisDist = [distTo](const std::array<float, 3>& a_v) { return distTo(a_v); };
				}
			}
			if (pestle.empty() && !byAxis) {
				a_p.partState = 2;
				std::string list;
				for (const auto& [root, pc] : pieces) {
					list += fmt::format(" [{} triangles, {:.1f} x {:.1f} x {:.1f}]", pc.tris, pc.d[0], pc.d[1], pc.d[2]);
				}
				spdlog::warn("Split {}: no pestle found among its {} pieces:{}", a_p.model, pieces.size(), list);
				return;
			}
			// a triangle is the pestle's: its piece is, or (welded) it lies wholly round the pestle's axis
			auto isPestle = [&](std::size_t s2, std::size_t t) {
				const int a = tri(s2, t, 0);
				if (a < 0) {
					return false;
				}
				if (!byAxis) {
					return pestle.count(find(a)) != 0;
				}
				for (int k = 0; k < 3; ++k) {
					const int w = tri(s2, t, k);
					if (w < 0 || g_axisDist(wpos[w]) >= axisR || wpos[w][2] <= axisFloor) {
						return false;
					}
				}
				return true;
			};
			// a hole in the bowl where the pestle was: open edges (used by one triangle) low down inside the pestle's bounds
			int holeEdges = 0, openEdges = 0;
			if (a_p.part == 1) {
				std::unordered_map<std::uint64_t, int> edges;
				for (std::size_t s2 = 0; s2 < shapes.size(); ++s2) {
					for (std::size_t t = 0; t < shapes[s2].idx.size() / 3; ++t) {
						int v[3] = { tri(s2, t, 0), tri(s2, t, 1), tri(s2, t, 2) };
						if (v[0] < 0 || isPestle(s2, t)) {
							continue;
						}
						for (int k = 0; k < 3; ++k) {
							const int a = (std::min)(v[k], v[(k + 1) % 3]), b = (std::max)(v[k], v[(k + 1) % 3]);
							++edges[(static_cast<std::uint64_t>(a) << 32) | static_cast<std::uint32_t>(b)];
						}
					}
				}
				const auto&  bw = pieces[bowl];  // (welded: the whole)
				const double top = bw.lo.z + 0.85 * (bw.hi.z - bw.lo.z);
				const double pad = 0.05 * pieces[bowl].d[0];
				for (const auto& [key, n] : edges) {
					if (n != 1) {
						continue;
					}
					++openEdges;
					const auto& a = wpos[key >> 32];
					const auto& b = wpos[key & 0xFFFFFFFF];
					const double m[3] = { (a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5, (a[2] + b[2]) * 0.5 };
					if (m[0] > plo.x - pad && m[0] < phi.x + pad && m[1] > plo.y - pad && m[1] < phi.y + pad && m[2] > plo.z - pad && m[2] < phi.z + pad && m[2] < top) {
						++holeEdges;
					}
				}
			}
			// this part's triangles, shape by shape, in buffers of our own
			std::vector<std::tuple<int, ::ID3D11Buffer*, std::uint32_t>> ibs;
			hb::Vec3 lo{ 1e9, 1e9, 1e9 }, hi{ -1e9, -1e9, -1e9 };
			bool     ok = true;
			for (std::size_t s2 = 0; s2 < shapes.size() && ok; ++s2) {
				std::vector<std::uint16_t> mine;
				for (std::size_t t = 0; t < shapes[s2].idx.size() / 3; ++t) {
					const int a = tri(s2, t, 0);
					if (a < 0 || isPestle(s2, t) != (a_p.part == 2)) {
						continue;
					}
					for (int k = 0; k < 3; ++k) {
						const auto v = shapes[s2].idx[t * 3 + k];
						mine.push_back(v);
						const float* q = &shapes[s2].pos[static_cast<std::size_t>(v) * 3];
						lo = { (std::min)(lo.x, double(q[0])), (std::min)(lo.y, double(q[1])), (std::min)(lo.z, double(q[2])) };
						hi = { (std::max)(hi.x, double(q[0])), (std::max)(hi.y, double(q[1])), (std::max)(hi.z, double(q[2])) };
					}
				}
				if (mine.empty()) {
					continue;
				}
				auto* ib = Render3D::MakeIndexBuffer(mine);
				if (!ib) {
					ok = false;  // (the graphics card isn't ready: next frame)
					break;
				}
				ibs.emplace_back(shapes[s2].index, ib, static_cast<std::uint32_t>(mine.size()));
			}
			if (!ok || ibs.empty()) {
				for (auto& [i, ib, n] : ibs) {
					ib->Release();
				}
				if (ok) {
					a_p.partState = 2;
				}
				return;
			}
			a_p.partIb = std::move(ibs);
			a_p.bmin = lo;
			a_p.bmax = hi;
			a_p.fmin = lo;
			a_p.fmax = hi;
			a_p.flatIndex = -1;
			a_p.measured = true;
			a_p.partState = holeEdges > 3 ? 3 : 1;
			if (a_p.part == 1) {
				spdlog::info("Split {}: {} pieces; the pestle {}; the bowl has {} open edges, {} where the pestle was",
					a_p.model, pieces.size(), byAxis ? "by its axis" : fmt::format("{} piece(s)", pestle.size()), openEdges, holeEdges);
			}
		}

		void TryBounds(Prop& a_p)
		{
			if (a_p.part != 0) {
				TrySplit(a_p);
				return;
			}
			if (a_p.measured || !a_p.node) {
				return;
			}
			hb::Vec3 lo{ 1e9, 1e9, 1e9 }, hi{ -1e9, -1e9, -1e9 };
			bool     all = true, any = false;
			int      shapes = 0, noData = 0, index = -1;
			std::string kinds;
			std::vector<ShapeBox> boxes;
			std::vector<hb::Vec3> pts;
			RE::BSVisit::TraverseScenegraphGeometries(a_p.node.get(), [&](RE::BSGeometry* a_geo) {
				++index;
				auto* tri = a_geo ? a_geo->AsTriShape() : nullptr;
				auto* rd = a_geo ? a_geo->GetGeometryRuntimeData().rendererData : nullptr;
				if (LeftOut(a_p, a_geo) || (!a_p.relaxed && !Visible(a_geo, a_p.node.get()))) {
					return RE::BSVisit::BSVisitControl::kContinue;  // (nor anything hidden: a marker's size isn't the thing's)
				}
				++shapes;
				if (a_p.tries == 0 && a_geo && a_geo->GetRTTI()) {
					kinds += fmt::format("{}'{}' ", a_geo->GetRTTI()->name, a_geo->name.c_str());
				}
				Buffers bufs;
				if (!BuffersOf(a_geo, bufs)) {
					++noData;
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				(void)rd;
				(void)tri;
				auto*         vb = bufs.vb;
				std::uint64_t desc = bufs.desc;
				const auto id = reinterpret_cast<std::uint64_t>(vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (desc * 0x9E3779B97F4A7C15ull);
				if (!a_p.asked) {
					Render3D::RequestMeasure(id, vb, desc, bufs.vertexCount, bufs.rawV);
				}
				float mn[3], mx[3];
				if (!Render3D::MeasureResult(id, mn, mx)) {
					all = false;
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				float rot[9], pos[3], sc;
				Relative(a_p.node->world, a_geo->world, rot, pos, sc);
				ShapeBox sb{ index, a_geo->name.c_str() ? a_geo->name.c_str() : "", { 1e9, 1e9, 1e9 }, { -1e9, -1e9, -1e9 } };
				std::vector<float> raw;
				if (Render3D::MeasurePoints(id, raw)) {
					// from its own vertices: its corners turned into the prop's space stand wider than it (a cuirass modelled
					// tilted measured three times its height, and was set that far over the table)
					hb::Vec3 plo{ 1e9, 1e9, 1e9 }, phi{ -1e9, -1e9, -1e9 };
					for (std::size_t k = 0; k + 2 < raw.size(); k += 3) {
						double w[3];
						for (int i = 0; i < 3; ++i) {
							w[i] = (rot[i * 3] * raw[k] + rot[i * 3 + 1] * raw[k + 1] + rot[i * 3 + 2] * raw[k + 2]) * sc + pos[i];
						}
						pts.push_back({ w[0], w[1], w[2] });
						plo = { (std::min)(plo.x, w[0]), (std::min)(plo.y, w[1]), (std::min)(plo.z, w[2]) };
						phi = { (std::max)(phi.x, w[0]), (std::max)(phi.y, w[1]), (std::max)(phi.z, w[2]) };
					}
					lo = { (std::min)(lo.x, plo.x), (std::min)(lo.y, plo.y), (std::min)(lo.z, plo.z) };
					hi = { (std::max)(hi.x, phi.x), (std::max)(hi.y, phi.y), (std::max)(hi.z, phi.z) };
					sb.lo = plo, sb.hi = phi;
					boxes.push_back(sb);
					any = true;
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				std::transform(sb.name.begin(), sb.name.end(), sb.name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				for (int c = 0; c < 8; ++c) {
					const float v[3] = { (c & 1) ? mx[0] : mn[0], (c & 2) ? mx[1] : mn[1], (c & 4) ? mx[2] : mn[2] };
					double      w[3];
					for (int i = 0; i < 3; ++i) {
						w[i] = (rot[i * 3] * v[0] + rot[i * 3 + 1] * v[1] + rot[i * 3 + 2] * v[2]) * sc + pos[i];
					}
					lo = { (std::min)(lo.x, w[0]), (std::min)(lo.y, w[1]), (std::min)(lo.z, w[2]) };
					hi = { (std::max)(hi.x, w[0]), (std::max)(hi.y, w[1]), (std::max)(hi.z, w[2]) };
					sb.lo = { (std::min)(sb.lo.x, w[0]), (std::min)(sb.lo.y, w[1]), (std::min)(sb.lo.z, w[2]) };
					sb.hi = { (std::max)(sb.hi.x, w[0]), (std::max)(sb.hi.y, w[1]), (std::max)(sb.hi.z, w[2]) };
				}
				boxes.push_back(sb);
				any = true;
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			a_p.asked = true;
			if (a_p.tries == 0) {
				spdlog::info("Mesh {}: {} shapes ({} without vertex data): {}", a_p.model, shapes, noData, kinds);
			}
			++a_p.tries;
			if (all && any) {
				a_p.measured = true;
				a_p.bmin = lo;
				a_p.bmax = hi;
				a_p.pts = std::move(pts);
				a_p.shapeBoxes = boxes;
				// the flattest of its shapes (its height over its width): in a dish, the food lying in the bowl
				a_p.flatIndex = -1;
				a_p.fmin = lo;
				a_p.fmax = hi;
				if (boxes.size() > 1) {
					double best = 1e9;
					for (const auto& b : boxes) {
						const double wide = (std::max)(b.hi.x - b.lo.x, b.hi.y - b.lo.y);
						const double flat = wide > 1e-3 ? (b.hi.z - b.lo.z) / wide : 1e9;
						if (flat < best) {
							best = flat;
							a_p.flatIndex = b.index;
							a_p.fmin = b.lo;
							a_p.fmax = b.hi;
						}
					}
				}
				spdlog::info("Measured {}: ({:.1f}, {:.1f}, {:.1f}) .. ({:.1f}, {:.1f}, {:.1f})", a_p.model, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
			} else if (a_p.tries > 45) {
				// the graphics card never said: go by the mesh's bounding sphere, so it shows at all
				const auto&  wb = a_p.node->worldBound;
				const auto&  w = a_p.node->world;
				const float  sc = w.scale != 0.0f ? w.scale : 1.0f;
				const auto   d = wb.center - w.translate;
				const auto   rt = w.rotate.Transpose();
				const double cx = (rt.entry[0][0] * d.x + rt.entry[0][1] * d.y + rt.entry[0][2] * d.z) / sc;
				const double cy = (rt.entry[1][0] * d.x + rt.entry[1][1] * d.y + rt.entry[1][2] * d.z) / sc;
				const double cz = (rt.entry[2][0] * d.x + rt.entry[2][1] * d.y + rt.entry[2][2] * d.z) / sc;
				const double r = wb.radius > 0.0f ? wb.radius / sc * 0.75 : 5.0;
				a_p.measured = true;
				a_p.bmin = { cx - r, cy - r, cz - r * 0.8 };
				a_p.bmax = { cx + r, cy + r, cz + r * 0.8 };
				spdlog::warn("Measured {} by its bounding sphere (radius {:.1f}): {} of {} shapes had no vertex data to read", a_p.model, r, noData, shapes);
			}
		}

		void Camera(float a_dt)
		{
			Overlay::ScreenSize(g_screenW, g_screenH);
			const float k = g_placed ? (std::min)(1.0f, a_dt * 3.0f) : 1.0f;
			g_camAt = g_camAt + (g_camWant - g_camAt) * k;
			g_camDist += (g_camDistWant - g_camDist) * k;
			const auto& cfg = Config::Get();
			const float aspect = g_screenW / (std::max)(1.0f, g_screenH);
			const float vfov = 38.0f * 0.0174533f;
			g_th = std::tan(vfov * 0.5f);
			// narrower screens than 16:9 step back, so the lab's width still fits
			const float wide = (std::max)(1.0f, (16.0f / 9.0f) / (std::max)(0.5f, aspect));
			const float dist = g_camDist / std::clamp(cfg.zoom, 0.5f, 2.0f) * wide;
			const float tilt = std::clamp(cfg.tiltDeg, 25.0f, 85.0f) * 0.0174533f;
			float at[3] = { static_cast<float>(g_camAt.x), static_cast<float>(g_camAt.y), static_cast<float>(g_camAt.z) };
			float eye[3] = { at[0], at[1] - std::cos(tilt) * dist, at[2] + std::sin(tilt) * dist };
			if (g_free) {
				const float kf = g_placed ? (std::min)(1.0f, a_dt * 4.0f) : 1.0f;
				g_eyeAt = g_eyeAt + (g_eyeWant - g_eyeAt) * kf;
				g_lookAt = g_lookAt + (g_lookWant - g_lookAt) * kf;
				g_fov += (g_fovWant - g_fov) * kf;
				g_th = std::tan(g_fov / std::clamp(cfg.zoom, 0.5f, 2.0f) * 0.0174533f * 0.5f);
				at[0] = static_cast<float>(g_lookAt.x), at[1] = static_cast<float>(g_lookAt.y), at[2] = static_cast<float>(g_lookAt.z);
				eye[0] = static_cast<float>(g_eyeAt.x), eye[1] = static_cast<float>(g_eyeAt.y), eye[2] = static_cast<float>(g_eyeAt.z);
			}
			float       f[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
			const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
			for (auto& v : f) {
				v /= fl;
			}
			const float up[3] = { 0, 0, 1 };
			float       r[3] = { f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0] };
			const float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
			for (auto& v : r) {
				v /= rl;
			}
			const float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
			auto        dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
			const float view[16] = { r[0], r[1], r[2], -dot(r, eye), u[0], u[1], u[2], -dot(u, eye), -f[0], -f[1], -f[2], dot(f, eye), 0, 0, 0, 1 };
			const float n = 1.0f, fa = 4000.0f;  // (far enough for a room round it)
			const float proj[16] = { 1.0f / (g_th * aspect), 0, 0, 0, 0, 1.0f / g_th, 0, 0, 0, 0, fa / (n - fa), n * fa / (n - fa), 0, 0, -1, 0 };
			for (int i = 0; i < 4; ++i) {
				for (int j = 0; j < 4; ++j) {
					float s = 0;
					for (int q = 0; q < 4; ++q) {
						s += proj[i * 4 + q] * view[q * 4 + j];
					}
					g_vp[i * 4 + j] = s;
				}
			}
			std::memcpy(g_eye, eye, sizeof(eye));
			std::memcpy(g_right, r, sizeof(r));
			std::memcpy(g_up, u, sizeof(u));
			std::memcpy(g_fwd, f, sizeof(f));
			g_placed = true;
		}

		// set when drawing the lab failed: it is closed on the next tick rather than drawn again every frame
		bool g_drawFailed = false;

		void SafeMenuDisplay()
		{
			if (g_drawFailed) {
				return;
			}
			__try {
				Overlay::OnMenuDisplay();
			} __except (Overlay::SehFilter(GetExceptionInformation(), "MenuDisplay")) {
				g_drawFailed = true;
				Overlay::DrawBroke();  // (not tried again: the interface was left half drawn)
			}
		}

		// ---- the menu: pauses the game, and is where the lab runs each frame
		class LabMenu : public RE::IMenu
		{
		public:
			static RE::IMenu* Create()
			{
				using Flag = RE::UI_MENU_FLAGS;
				auto* m = new LabMenu();
				// the game pauses and hushes while you work at the stone (its sounds are ours, played over it)
				m->menuFlags.set(Flag::kPausesGame, Flag::kDisablePauseMenu, Flag::kUsesMenuContext, Flag::kCustomRendering, Flag::kRequiresUpdate);
				m->depthPriority = 12;  // over the crafting menu we sit on
				return m;
			}

			RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_message) override
			{
				switch (a_message.type.get()) {
				case RE::UI_MESSAGE_TYPE::kShow:
					g_shown = true;
					g_shownAt = std::chrono::steady_clock::now();
					g_placed = false;
					HushGame(true);
					if (auto* subs = RE::SubtitleManager::GetSingleton()) {
						subs->KillSubtitles();
					}
					break;
				case RE::UI_MESSAGE_TYPE::kHide:
				case RE::UI_MESSAGE_TYPE::kForceHide:
					if (g_shown) {
						g_shown = false;
						HushGame(false);
						Render3D::Clear();
					}
					break;
				default:
					break;
				}
				return RE::IMenu::ProcessMessage(a_message);
			}

			void AdvanceMovie(float a_interval, std::uint32_t a_currentTime) override
			{
				// menus keep advancing while the game is paused: the lab runs here, before the frame draws
				__try {
					Enchant::Tick(a_interval);
					Scene::Update(a_interval);
				} __except (Overlay::SehFilter(GetExceptionInformation(), "Tick")) {
					g_failed = true;
				}
				if (g_failed || g_drawFailed || (g_open && Overlay::Broken())) {
					g_failed = false;
					Enchant::Abort();
					g_drawFailed = false;
				}
				RE::IMenu::AdvanceMovie(a_interval, a_currentTime);
			}

			void PostDisplay() override
			{
				RE::IMenu::PostDisplay();
				SafeMenuDisplay();  // the lab drawn here, so the game's cursor (a menu above ours) draws over it
			}

		private:
			static inline bool g_failed = false;
		};
	}

	void Register()
	{
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->Register(kMenuName, LabMenu::Create);
			spdlog::info("Menu registered");
		}
	}

	void Open()
	{
		if (g_open) {
			return;
		}
		g_open = true;
		if (!g_root) {
			g_root = RE::NiPointer<RE::NiNode>(RE::NiNode::Create(64));
		}
		Overlay::SetOpen(true);
		if (auto* q = RE::UIMessageQueue::GetSingleton()) {
			q->AddMessage(kMenuName, RE::UI_MESSAGE_TYPE::kShow, nullptr);
		}
	}

	void Close()
	{
		if (!g_open) {
			return;
		}
		g_open = false;
		Overlay::SetOpen(false);
		RemoveAll();
		g_sprites.clear();
		g_fxMax.clear();
		g_fxAdd.clear();
		for (auto& t : g_fxTex) {
			t = nullptr;
		}
		g_bloom = 0.0f;
		g_exposure = 1.1f;
		g_previewTone = false;
		g_meshes.clear();
		g_fireCol[0] = 1.0f, g_fireCol[1] = 0.44f, g_fireCol[2] = 0.13f;
		g_fireReach = 0.0f;
		g_place = Render3D::Frame{};
		Render3D::Clear();
		if (auto* q = RE::UIMessageQueue::GetSingleton()) {
			q->AddMessage(kMenuName, RE::UI_MESSAGE_TYPE::kHide, nullptr);
		}
	}

	bool IsOpen() { return g_open; }

	void Preload(const std::vector<std::string>& a_models)
	{
		// loaded once now (the game's model cache keeps them while they're held), so opening the lab only copies them
		static std::vector<RE::NiPointer<RE::NiNode>> s_held;
		for (const auto& m : a_models) {
			RE::NiPointer<RE::NiNode>         node;
			RE::BSModelDB::DBTraits::ArgsType args{};
			RE::BSModelDB::Demand(m.c_str(), node, args);
			if (node) {
				s_held.push_back(node);
			}
		}
	}

	Id Add(const std::string& a_model)
	{
		if (!g_root) {
			g_root = RE::NiPointer<RE::NiNode>(RE::NiNode::Create(64));
		}
		auto node = Instance(a_model);
		if (!node) {
			return -1;
		}
		int id = -1;
		for (int i = 0; i < static_cast<int>(g_props.size()); ++i) {
			if (!g_props[i].used) {
				id = i;
				break;
			}
		}
		if (id < 0) {
			id = static_cast<int>(g_props.size());
			g_props.emplace_back();
		}
		auto& p = g_props[id];
		p = Prop{};
		p.used = true;
		p.model = a_model;
		p.node = node;
		node->local = RE::NiTransform();
		g_root->AttachChild(node.get(), true);
		return id;
	}

	bool Valid(Id a_id) { return a_id >= 0 && a_id < static_cast<int>(g_props.size()) && g_props[a_id].used; }

	void Remove(Id a_id)
	{
		if (!Valid(a_id)) {
			return;
		}
		auto& p = g_props[a_id];
		if (p.node && g_root) {
			g_root->DetachChild2(p.node.get());
		}
		for (auto& [i, ib, n] : p.partIb) {
			if (ib) {
				ib->Release();
			}
		}
		p = Prop{};
	}

	void RemoveAll()
	{
		for (int i = 0; i < static_cast<int>(g_props.size()); ++i) {
			Remove(i);
		}
		g_props.clear();
		Render3D::ForgetMeasures();
	}

	void Place(Id a_id, const hb::Vec3& a_pos, const hb::Quat& a_rot, float a_scale)
	{
		if (!Valid(a_id)) {
			return;
		}
		auto& p = g_props[a_id];
		p.node->local.translate = { static_cast<float>(a_pos.x), static_cast<float>(a_pos.y), static_cast<float>(a_pos.z) };
		p.node->local.rotate = FromQuat(a_rot);
		p.node->local.scale = a_scale;
		p.placed = true;
	}

	::ID3D11ShaderResourceView* FoodTexture(Id a_id)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return nullptr;
		}
		auto&                       p = g_props[a_id];
		::ID3D11ShaderResourceView* found = nullptr;
		int                         shapeIndex = -1;
		RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
			++shapeIndex;
			if (!a_geo || found) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			std::string n = a_geo->name.c_str() ? a_geo->name.c_str() : "";
			std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (n.find("bowl") != std::string::npos || n.find("plate") != std::string::npos || n.find("spoon") != std::string::npos) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			::ID3D11ShaderResourceView* d = nullptr;
			for (const auto& sw : p.swaps) {
				const bool named = !sw.shape.empty() && _stricmp(sw.shape.c_str(), a_geo->name.c_str()) == 0;
				if (named || (sw.shape.empty() && sw.index == shapeIndex)) {
					d = SrvOfPath(sw.diffuse.c_str());
				}
			}
			if (!d) {
				auto* prop = a_geo->GetGeometryRuntimeData().shaderProperty.get();
				auto* lit = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
				auto* mat = lit ? static_cast<RE::BSLightingShaderMaterialBase*>(lit->material) : nullptr;
				if (mat) {
					d = SrvOf(mat->diffuseTexture.get());
					if (!d && mat->textureSet) {
						d = SrvOfPath(mat->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse));
					}
				}
			}
			found = d;
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		return found;
	}

	void HideShapes(Id a_id, std::vector<std::string> a_words)
	{
		if (Valid(a_id)) {
			g_props[a_id].hideShapes = std::move(a_words);
			g_props[a_id].measured = false;
			g_props[a_id].asked = false;
		}
	}

	void KeepShapes(Id a_id, std::vector<std::string> a_words)
	{
		if (Valid(a_id)) {
			g_props[a_id].keepShapes = std::move(a_words);
			g_props[a_id].measured = false;
			g_props[a_id].asked = false;
		}
	}

	bool TexturePaths(Id a_id, std::string& a_diffuse, std::string& a_normal)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return false;
		}
		bool found = false;
		RE::BSVisit::TraverseScenegraphGeometries(g_props[a_id].node.get(), [&](RE::BSGeometry* a_geo) {
			auto* prop = a_geo ? a_geo->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
			auto* lit = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
			auto* mat = lit ? static_cast<RE::BSLightingShaderMaterialBase*>(lit->material) : nullptr;
			auto* set = mat ? mat->textureSet.get() : nullptr;
			if (!set) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			const char* d = set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);
			const char* n = set->GetTexturePath(RE::BSTextureSet::Texture::kNormal);
			a_diffuse = d ? d : "";
			a_normal = n ? n : "";
			found = !a_diffuse.empty();
			return found ? RE::BSVisit::BSVisitControl::kStop : RE::BSVisit::BSVisitControl::kContinue;
		});
		return found;
	}

	void SetPart(Id a_id, int a_part)
	{
		if (Valid(a_id)) {
			auto& p = g_props[a_id];
			p.part = a_part;
			p.partState = 0;
			p.measured = false;
			p.asked = false;
			p.tries = 0;
		}
	}

	int PartState(Id a_id) { return Valid(a_id) ? g_props[a_id].partState : 2; }

	int Drawn(Id a_id) { return Valid(a_id) ? g_props[a_id].drawn : 0; }

	void Relax(Id a_id)
	{
		if (Valid(a_id)) {
			auto& p = g_props[a_id];
			p.relaxed = true;
			p.measured = false;
			p.asked = false;
			p.tries = 0;
		}
	}

	std::string WhyNotDrawn(Id a_id)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return "not loaded";
		}
		auto&       p = g_props[a_id];
		std::string out;
		int         n = 0;
		RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
			++n;
			const char* kind = a_geo && a_geo->GetRTTI() ? a_geo->GetRTTI()->name : "?";
			std::string why;
			auto*       tri = a_geo ? a_geo->AsTriShape() : nullptr;
			auto&       gd = a_geo->GetGeometryRuntimeData();
			auto*       prop = gd.shaderProperty.get();
			auto*       lit = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
			Buffers     bufs;
			if (!tri) {
				why = "not a triangle shape";
			} else if (!Visible(a_geo, p.node.get())) {
				why = "hidden";
			} else if (!lit) {
				why = fmt::format("its shader isn't a lighting shader ({})", prop && prop->GetRTTI() ? prop->GetRTTI()->name : "none");
			} else if (!lit->material) {
				why = "no material";
			} else if (!BuffersOf(a_geo, bufs)) {
				why = fmt::format("no vertex data on the graphics card (renderer data {}, skin {})", gd.rendererData ? "yes" : "none", gd.skinInstance ? "yes" : "none");
			} else {
				why = "drawable";
			}
			out += fmt::format("{}[{} '{}': {}]", out.empty() ? "" : " ", kind, a_geo && a_geo->name.c_str() ? a_geo->name.c_str() : "", why);
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		return n ? out : "no shapes at all";
	}

	bool TopPoint(Id a_id, hb::Vec3& a_out)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return false;
		}
		auto& p = g_props[a_id];
		if (p.topState == 2) {
			a_out = p.top;
			return true;
		}
		if (p.topState == 3) {
			return false;
		}
		std::vector<float> all;
		bool               ready = true;
		RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
			Buffers bufs;
			if (LeftOut(p, a_geo) || !BuffersOf(a_geo, bufs) || !Visible(a_geo, p.node.get())) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			const auto id = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
			std::vector<float>         pos;
			std::vector<std::uint16_t> idx;
			if (!Render3D::GeometryResult(id, pos, idx)) {
				Render3D::RequestGeometry(id, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
				ready = false;
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			float rot[9], tr[3], sc;
			Relative(p.node->world, a_geo->world, rot, tr, sc);
			for (std::size_t k = 0; k + 2 < pos.size(); k += 3) {
				for (int i = 0; i < 3; ++i) {
					all.push_back((rot[i * 3] * pos[k] + rot[i * 3 + 1] * pos[k + 1] + rot[i * 3 + 2] * pos[k + 2]) * sc + tr[i]);
				}
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		if (!ready || all.empty()) {
			if (++p.topTries > 120) {
				p.topState = 3;
			}
			return false;
		}
		float lo = 1e9f, hi = -1e9f;
		for (std::size_t k = 2; k < all.size(); k += 3) {
			lo = (std::min)(lo, all[k]);
			hi = (std::max)(hi, all[k]);
		}
		// the middle of what's near the very top (a candle's wick, the tallest candle's tip)
		const float cut = hi - (hi - lo) * 0.04f;
		double      sx = 0, sy = 0;
		int         n = 0;
		for (std::size_t k = 0; k + 2 < all.size(); k += 3) {
			if (all[k + 2] >= cut) {
				sx += all[k];
				sy += all[k + 1];
				++n;
			}
		}
		p.top = { sx / (std::max)(1, n), sy / (std::max)(1, n), hi };
		p.topState = 2;
		a_out = p.top;
		return true;
	}

	// The tops of a mesh's candles, found from its shapes named for wax or candles: each candle is a piece of mesh of
	// its own (its triangles joined, seams welded), taller than it is wide; its wick the middle of its topmost ring.
	// Candles moulded into one piece with their puddle are found as the high points of that piece instead.
	int CandleTops(Id a_id, std::vector<hb::Vec3>& a_out)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return 3;
		}
		auto& p = g_props[a_id];
		if (p.wickState >= 2) {
			a_out = p.wicks;
			return p.wickState;
		}
		struct Piece
		{
			std::vector<float> v;  // x y z, in the prop's space
			bool               named = false;  // from a shape named for wax or candles
		};
		struct Shape
		{
			bool                       named = false;
			std::vector<float>         w;  // its points in the prop's space
			std::vector<std::uint16_t> idx;
			float                      lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
		};
		std::vector<Shape> shapes;
		std::vector<Piece> pieces;
		std::vector<float> others;
		bool               ready = true, any = false;
		RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
			std::string nm = a_geo && a_geo->name.c_str() ? a_geo->name.c_str() : "";
			std::transform(nm.begin(), nm.end(), nm.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			const bool candle = nm.find("wax") != std::string::npos || nm.find("candle") != std::string::npos;
			if (auto* sp = a_geo ? a_geo->GetGeometryRuntimeData().shaderProperty.get() : nullptr; sp && netimmerse_cast<RE::BSEffectShaderProperty*>(sp)) {
				return RE::BSVisit::BSVisitControl::kContinue;  // (a glow: no candle in it)
			}
			Buffers bufs;
			if (LeftOut(p, a_geo) || !BuffersOf(a_geo, bufs) || !Visible(a_geo, p.node.get())) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			any = any || candle;
			const auto id = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
			std::vector<float>         pos;
			std::vector<std::uint16_t> idx;
			if (!Render3D::GeometryResult(id, pos, idx)) {
				Render3D::RequestGeometry(id, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
				ready = false;
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			float rot[9], tr[3], sc;
			Relative(p.node->world, a_geo->world, rot, tr, sc);
			Shape s;
			s.named = candle;
			s.idx = std::move(idx);
			const std::size_t nv = pos.size() / 3;
			s.w.resize(nv * 3);
			for (std::size_t k = 0; k < nv; ++k) {
				for (int i = 0; i < 3; ++i) {
					s.w[k * 3 + i] = (rot[i * 3] * pos[k * 3] + rot[i * 3 + 1] * pos[k * 3 + 1] + rot[i * 3 + 2] * pos[k * 3 + 2]) * sc + tr[i];
					s.lo[i] = (std::min)(s.lo[i], s.w[k * 3 + i]);
					s.hi[i] = (std::max)(s.hi[i], s.w[k * 3 + i]);
				}
			}
			if (nv) {
				shapes.push_back(std::move(s));
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		if (any && ready) {
			// The wax's reach; a shape within it standing up out of it is the candles themselves (a replacer whose wax
			// is only the drips and puddles, its candles another shape set in them)
			float wlo[3] = { 1e9f, 1e9f, 1e9f }, whi[3] = { -1e9f, -1e9f, -1e9f };
			for (const auto& s : shapes) {
				if (s.named) {
					for (int i = 0; i < 3; ++i) {
						wlo[i] = (std::min)(wlo[i], s.lo[i]);
						whi[i] = (std::max)(whi[i], s.hi[i]);
					}
				}
			}
			for (auto& s : shapes) {
				const bool standing = !s.named && s.lo[0] >= wlo[0] - 6 && s.hi[0] <= whi[0] + 6 && s.lo[1] >= wlo[1] - 6 && s.hi[1] <= whi[1] + 6 &&
				                      s.lo[2] >= wlo[2] - 2 && s.hi[2] > whi[2] + 2;
				if (!s.named && !standing) {
					others.insert(others.end(), s.w.begin(), s.w.end());  // (what may stand on the wax)
					continue;
				}
				const auto&       w = s.w;
				const auto&       idx = s.idx;
				const std::size_t nv = w.size() / 3;
				// weld the seams (the same spot split for its texture), then join along the triangles
				std::vector<std::uint32_t> up(nv);
				for (std::uint32_t k = 0; k < nv; ++k) {
					up[k] = k;
				}
				std::function<std::uint32_t(std::uint32_t)> root = [&](std::uint32_t a) {
					while (up[a] != a) {
						up[a] = up[up[a]];
						a = up[a];
					}
					return a;
				};
				auto join = [&](std::uint32_t a, std::uint32_t b) {
					a = root(a);
					b = root(b);
					if (a != b) {
						up[a] = b;
					}
				};
				std::map<std::tuple<int, int, int>, std::uint32_t> at;
				for (std::uint32_t k = 0; k < nv; ++k) {
					const auto key = std::make_tuple(static_cast<int>(std::lround(w[k * 3] * 20)), static_cast<int>(std::lround(w[k * 3 + 1] * 20)), static_cast<int>(std::lround(w[k * 3 + 2] * 20)));
					auto [it, fresh] = at.emplace(key, k);
					if (!fresh) {
						join(k, it->second);
					}
				}
				for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
					if (idx[t] < nv && idx[t + 1] < nv && idx[t + 2] < nv) {
						join(idx[t], idx[t + 1]);
						join(idx[t], idx[t + 2]);
					}
				}
				std::map<std::uint32_t, std::size_t> which;
				for (std::uint32_t k = 0; k < nv; ++k) {
					auto [it, fresh] = which.emplace(root(k), pieces.size());
					if (fresh) {
						pieces.emplace_back();
						pieces.back().named = s.named;
					}
					auto& v = pieces[it->second].v;
					v.insert(v.end(), { w[k * 3], w[k * 3 + 1], w[k * 3 + 2] });
				}
			}
		}
		if (!any) {
			p.wickState = 3;
			return 3;
		}
		if (!ready) {
			if (++p.wickTries > 120) {
				p.wickState = 3;
				return 3;
			}
			return 0;
		}
		std::vector<hb::Vec3> tops;
		auto ringMiddle = [](const std::vector<float>& v, float a_cut, float a_top) {
			double sx = 0, sy = 0;
			int    n = 0;
			for (std::size_t k = 0; k + 2 < v.size(); k += 3) {
				if (v[k + 2] >= a_cut) {
					sx += v[k];
					sy += v[k + 1];
					++n;
				}
			}
			return hb::Vec3{ sx / (std::max)(1, n), sy / (std::max)(1, n), a_top };
		};
		std::vector<hb::Vec3> bodyTops;  // candles found standing in the wax
		std::vector<float>    waxPts;
		for (const auto& s : shapes) {
			if (s.named) {
				waxPts.insert(waxPts.end(), s.w.begin(), s.w.end());
			}
		}
		for (const auto& pc : pieces) {
			float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
			for (std::size_t k = 0; k + 2 < pc.v.size(); k += 3) {
				for (int i = 0; i < 3; ++i) {
					lo[i] = (std::min)(lo[i], pc.v[k + i]);
					hi[i] = (std::max)(hi[i], pc.v[k + i]);
				}
			}
			const float h = hi[2] - lo[2], wd = (std::max)(hi[0] - lo[0], hi[1] - lo[1]);
			if (pc.v.size() < 9 || h < 0.8f) {
				continue;  // a drip, a flat puddle
			}
			if (!pc.named) {  // (a shape standing in the wax: only a wick, or a candle on its own with its foot in the wax)
				if (wd <= 1.5f && h >= 0.4f && h <= 4 && h >= wd) {
					// a wick (Ruins Clutter Improved's: its candles one piece with their ridge, each wick its own): the
					// flame from just under its tip
					bodyTops.push_back({ (lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0, hi[2] - 0.6 });
					continue;
				}
				if (wd <= 10 && h >= 2 && h >= wd * 0.6f) {
					const float cx = (lo[0] + hi[0]) / 2, cy = (lo[1] + hi[1]) / 2;
					bool        inWax = false;
					for (std::size_t k = 0; k + 2 < waxPts.size() && !inWax; k += 3) {
						const float ex = waxPts[k] - cx, ey = waxPts[k + 1] - cy;
						inWax = ex * ex + ey * ey <= 36 && waxPts[k + 2] >= lo[2] - 2 && waxPts[k + 2] <= lo[2] + 6;
					}
					if (inWax) {
						bodyTops.push_back(ringMiddle(pc.v, hi[2] - (std::max)(0.3f, h * 0.06f), hi[2]));
					}
				}
				continue;
			}
			if (wd <= 14 && h >= wd * 0.35f) {  // one candle
				tops.push_back(ringMiddle(pc.v, hi[2] - (std::max)(0.3f, h * 0.06f), hi[2]));
				continue;
			}
			// several candles in one piece: its high points, a cell's height the highest of none higher near it
			std::map<std::pair<int, int>, float> cell;
			for (std::size_t k = 0; k + 2 < pc.v.size(); k += 3) {
				const auto key = std::make_pair(static_cast<int>(std::floor(pc.v[k])), static_cast<int>(std::floor(pc.v[k + 1])));
				auto [it, fresh] = cell.emplace(key, pc.v[k + 2]);
				if (!fresh) {
					it->second = (std::max)(it->second, pc.v[k + 2]);
				}
			}
			for (const auto& [c, z] : cell) {
				if (z < lo[2] + (std::max)(2.0f, h * 0.3f)) {
					continue;
				}
				bool  peak = true;
				float low = z;  // (a flat top, a holder's rim, isn't a candle: one stands up out of what's round it)
				for (int dx = -4; dx <= 4 && peak; ++dx) {
					for (int dy = -4; dy <= 4 && peak; ++dy) {
						if ((dx || dy) && dx * dx + dy * dy <= 16) {
							auto o = cell.find({ c.first + dx, c.second + dy });
							if (o != cell.end()) {
								low = (std::min)(low, o->second);
								if (o->second > z || (o->second == z && std::make_pair(c.first + dx, c.second + dy) < c)) {
									peak = false;
								}
							}
						}
					}
				}
				if (peak && low < z - 1.0f) {
					// the ring round this top, from the points near it
					std::vector<float> around;
					for (std::size_t k = 0; k + 2 < pc.v.size(); k += 3) {
						const float ex = pc.v[k] - (c.first + 0.5f), ey = pc.v[k + 1] - (c.second + 0.5f);
						if (ex * ex + ey * ey <= 9) {
							around.insert(around.end(), { pc.v[k], pc.v[k + 1], pc.v[k + 2] });
						}
					}
					tops.push_back(ringMiddle(around, z - 0.3f, z));
				}
			}
		}
		spdlog::info("  candle tops: {} from the wax, {} from candles standing in it", tops.size(), bodyTops.size());
		const bool onCandles = bodyTops.size() >= 2;
		if (onCandles) {
			tops = bodyTops;  // the candles themselves, rather than the wax's high points round them
		}
		// A replacer's wax may be only the drips and puddle, its candles another shape standing in it: each top is
		// followed up whatever stands on it, without a gap, to the candle's own top
		for (auto& t : tops) {
			if (onCandles) {
				break;  // (already on the candles' own tops)
			}
			std::vector<std::array<float, 3>> col;
			for (std::size_t k = 0; k + 2 < others.size(); k += 3) {
				const double ex = others[k] - t.x, ey = others[k + 1] - t.y;
				if (ex * ex + ey * ey <= 9 && others[k + 2] >= t.z - 0.5 && others[k + 2] <= t.z + 40) {
					col.push_back({ others[k], others[k + 1], others[k + 2] });
				}
			}
			std::sort(col.begin(), col.end(), [](const auto& a, const auto& b) { return a[2] < b[2]; });
			double top = t.z;
			for (const auto& c : col) {
				if (c[2] > top + 1.5) {
					break;
				}
				top = (std::max)(top, static_cast<double>(c[2]));
			}
			if (top > t.z + 0.5) {
				double sx = 0, sy = 0;
				int    n = 0;
				for (const auto& c : col) {
					if (c[2] >= top - 0.3 && c[2] <= top) {
						sx += c[0];
						sy += c[1];
						++n;
					}
				}
				t = { n ? sx / n : t.x, n ? sy / n : t.y, top };
			}
		}
		// a high point of the wax beside a candle standing well above it is a drip on the candle's flank, not a wick
		{
			std::vector<hb::Vec3> kept;
			for (const auto& t : tops) {
				bool under = false;
				for (const auto& o : tops) {
					if ((t.x - o.x) * (t.x - o.x) + (t.y - o.y) * (t.y - o.y) < 5.0 * 5.0 && o.z >= t.z + 3) {
						under = true;
						break;
					}
				}
				if (!under) {
					kept.push_back(t);
				}
			}
			tops = std::move(kept);
		}
		// one flame to a candle: a wick or rim found twice (the wick its own piece) kept as the higher
		std::vector<hb::Vec3> out;
		std::sort(tops.begin(), tops.end(), [](const hb::Vec3& a, const hb::Vec3& b) { return a.z > b.z; });
		for (const auto& t : tops) {
			bool dup = false;
			for (const auto& o : out) {
				if ((t.x - o.x) * (t.x - o.x) + (t.y - o.y) * (t.y - o.y) < 2.5 * 2.5) {
					dup = true;
					break;
				}
			}
			if (!dup && out.size() < 24) {
				out.push_back(t);
			}
		}
		p.wicks = out;
		p.wickState = 2;
		a_out = out;
		return 2;
	}

	// How high a mesh's surface stands over a square (in its own space): the middle of the highest points under a grid
	// of straight drops into its triangles, those between a_zlo and a_zhi (a table's top, not what stands on it)
	int SurfaceZ(Id a_id, double a_x, double a_y, double a_half, double a_zlo, double a_zhi, double& a_z)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return 3;
		}
		auto&                 p = g_props[a_id];
		constexpr int         kN = 7;
		std::vector<double>   best(kN * kN, -1e9);
		bool                  ready = true;
		RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
			if (auto* sp = a_geo ? a_geo->GetGeometryRuntimeData().shaderProperty.get() : nullptr; sp && netimmerse_cast<RE::BSEffectShaderProperty*>(sp)) {
				return RE::BSVisit::BSVisitControl::kContinue;  // (a glow is no surface)
			}
			Buffers bufs;
			if (LeftOut(p, a_geo) || !BuffersOf(a_geo, bufs) || !Visible(a_geo, p.node.get())) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			const auto id = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
			std::vector<float>         pos;
			std::vector<std::uint16_t> idx;
			if (!Render3D::GeometryResult(id, pos, idx)) {
				Render3D::RequestGeometry(id, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
				ready = false;
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			float rot[9], tr[3], sc;
			Relative(p.node->world, a_geo->world, rot, tr, sc);
			const std::size_t   nv = pos.size() / 3;
			std::vector<double> w(nv * 3);
			for (std::size_t k = 0; k < nv; ++k) {
				for (int i = 0; i < 3; ++i) {
					w[k * 3 + i] = (rot[i * 3] * pos[k * 3] + rot[i * 3 + 1] * pos[k * 3 + 1] + rot[i * 3 + 2] * pos[k * 3 + 2]) * sc + tr[i];
				}
			}
			for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
				if (idx[t] >= nv || idx[t + 1] >= nv || idx[t + 2] >= nv) {
					continue;
				}
				const double* A = &w[idx[t] * 3];
				const double* B = &w[idx[t + 1] * 3];
				const double* C = &w[idx[t + 2] * 3];
				const double  d = (B[1] - C[1]) * (A[0] - C[0]) + (C[0] - B[0]) * (A[1] - C[1]);
				if (std::abs(d) < 1e-9) {
					continue;  // (an upright face: no drop lands on it)
				}
				const double xl = (std::min)({ A[0], B[0], C[0] }), xh = (std::max)({ A[0], B[0], C[0] });
				const double yl = (std::min)({ A[1], B[1], C[1] }), yh = (std::max)({ A[1], B[1], C[1] });
				for (int gy = 0; gy < kN; ++gy) {
					const double y = a_y - a_half + 2 * a_half * gy / (kN - 1);
					if (y < yl || y > yh) {
						continue;
					}
					for (int gx = 0; gx < kN; ++gx) {
						const double x = a_x - a_half + 2 * a_half * gx / (kN - 1);
						if (x < xl || x > xh) {
							continue;
						}
						const double l1 = ((B[1] - C[1]) * (x - C[0]) + (C[0] - B[0]) * (y - C[1])) / d;
						const double l2 = ((C[1] - A[1]) * (x - C[0]) + (A[0] - C[0]) * (y - C[1])) / d;
						const double l3 = 1 - l1 - l2;
						if (l1 < -1e-6 || l2 < -1e-6 || l3 < -1e-6) {
							continue;
						}
						const double z = l1 * A[2] + l2 * B[2] + l3 * C[2];
						if (z >= a_zlo && z <= a_zhi) {
							best[gy * kN + gx] = (std::max)(best[gy * kN + gx], z);
						}
					}
				}
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		if (!ready) {
			return 0;
		}
		std::vector<double> hits;
		for (double b : best) {
			if (b > -1e8) {
				hits.push_back(b);
			}
		}
		if (hits.size() < kN * kN / 2) {
			return 3;  // (most of the square open: no table top there)
		}
		std::sort(hits.begin(), hits.end());
		a_z = hits[hits.size() / 2];
		return 2;
	}

	std::vector<hb::Vec3> NodesStartingWith(Id a_id, const char* a_prefix)
	{
		std::vector<hb::Vec3> out;
		if (!Valid(a_id) || !g_props[a_id].node || !a_prefix) {
			return out;
		}
		auto&                         p = g_props[a_id];
		const std::string_view        pre(a_prefix);
		std::function<void(RE::NiAVObject*, int)> walk = [&](RE::NiAVObject* a_o, int a_depth) {
			if (!a_o || a_depth > 32) {
				return;
			}
			const std::string_view nm(a_o->name.c_str() ? a_o->name.c_str() : "");
			if (nm.size() >= pre.size() && _strnicmp(nm.data(), pre.data(), pre.size()) == 0) {
				float rot[9], pos[3], sc;
				Relative(p.node->world, a_o->world, rot, pos, sc);
				out.push_back({ pos[0], pos[1], pos[2] });
			}
			if (auto* n = a_o->AsNode()) {
				for (auto& c : n->GetChildren()) {
					walk(c.get(), a_depth + 1);
				}
			}
		};
		walk(p.node.get(), 0);
		return out;
	}

	bool NodeAt(Id a_id, const char* a_name, hb::Vec3& a_out)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return false;
		}
		auto& p = g_props[a_id];
		auto* o = p.node->GetObjectByName(RE::BSFixedString(a_name));
		if (!o) {
			return false;
		}
		float rot[9], pos[3], sc;
		Relative(p.node->world, o->world, rot, pos, sc);
		a_out = { pos[0], pos[1], pos[2] };
		return true;
	}

	std::vector<ShapeBox> ShapeBoxes(Id a_id)
	{
		if (!Valid(a_id) || !g_props[a_id].measured) {
			return {};
		}
		return g_props[a_id].shapeBoxes;
	}

	std::vector<std::string> ShapeNames(Id a_id)
	{
		std::vector<std::string> out;
		if (!Valid(a_id) || !g_props[a_id].node) {
			return out;
		}
		RE::BSVisit::TraverseScenegraphGeometries(g_props[a_id].node.get(), [&](RE::BSGeometry* a_geo) {
			std::string n = a_geo && a_geo->name.c_str() ? a_geo->name.c_str() : "";
			std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			out.push_back(std::move(n));
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		return out;
	}

	void SwapTextures(Id a_id, const std::string& a_shape, int a_index, const std::string& a_diffuse, const std::string& a_normal)
	{
		if (Valid(a_id)) {
			auto full = [](const std::string& a_p) {
				if (a_p.empty()) {
					return a_p;
				}
				std::string l = a_p;
				std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				return l.rfind("textures\\", 0) == 0 || l.rfind("textures/", 0) == 0 ? a_p : "textures\\" + a_p;
			};
			g_props[a_id].swaps.push_back({ a_shape, full(a_diffuse), full(a_normal), a_index });
		}
	}

	void Stretch(Id a_id, float a_x, float a_y, float a_z)
	{
		if (Valid(a_id)) {
			auto& p = g_props[a_id];
			p.scale3[0] = a_x;
			p.scale3[1] = a_y;
			p.scale3[2] = a_z;
		}
	}

	void StretchWorld(Id a_id, float a_x, float a_y, float a_z)
	{
		if (Valid(a_id)) {
			auto& p = g_props[a_id];
			p.world3[0] = a_x;
			p.world3[1] = a_y;
			p.world3[2] = a_z;
		}
	}

	// a weapon's blood splatter shapes, hidden in the mesh itself until it draws blood: they stay hidden
	static bool BloodFx(const RE::NiAVObject* a_obj)
	{
		std::string n = a_obj->name.c_str() ? a_obj->name.c_str() : "";
		std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return n.find("blood") != std::string::npos;
	}

	void Unhide(Id a_id)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return;
		}
		auto& p = g_props[a_id];
		int   n = 0;
		RE::BSVisit::TraverseScenegraphObjects(p.node.get(), [&](RE::NiAVObject* a_obj) {
			if (a_obj && a_obj->GetFlags().any(RE::NiAVObject::Flag::kHidden) && !BloodFx(a_obj)) {
				a_obj->SetAppCulled(false);
				++n;
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		if (n) {
			p.measured = false;
			p.asked = false;
			p.tries = 0;
			spdlog::info("{}: {} part(s) the game had hidden shown", p.model, n);
		}
	}

	bool TurnedBounds(Id a_id, const hb::Quat& a_rot, hb::Vec3& a_min, hb::Vec3& a_max)
	{
		if (!Valid(a_id)) {
			return false;
		}
		auto& p = g_props[a_id];
		TryBounds(p);
		if (!p.measured || p.pts.empty()) {
			return false;
		}
		a_min = { 1e9, 1e9, 1e9 }, a_max = { -1e9, -1e9, -1e9 };
		for (const auto& v : p.pts) {
			const hb::Vec3 w = a_rot.Rotate(v);
			a_min = { (std::min)(a_min.x, w.x), (std::min)(a_min.y, w.y), (std::min)(a_min.z, w.z) };
			a_max = { (std::max)(a_max.x, w.x), (std::max)(a_max.y, w.y), (std::max)(a_max.z, w.z) };
		}
		return true;
	}

	std::string Describe(Id a_id)
	{
		if (!Valid(a_id)) {
			return fmt::format("prop {}: none", a_id);
		}
		auto& p = g_props[a_id];
		int   shapes = 0, tris = 0, shown = 0, leftOut = 0, lit = 0, effect = 0, bufs = 0;
		std::string names;
		if (p.node) {
			RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
				++shapes;
				auto* tri = a_geo ? a_geo->AsTriShape() : nullptr;
				if (!tri) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				++tris;
				if (Visible(a_geo, p.node.get())) {
					++shown;
				}
				if (LeftOut(p, a_geo)) {
					++leftOut;
				}
				auto* prop = a_geo->GetGeometryRuntimeData().shaderProperty.get();
				if (prop && netimmerse_cast<RE::BSLightingShaderProperty*>(prop)) {
					++lit;
				} else if (prop && netimmerse_cast<RE::BSEffectShaderProperty*>(prop)) {
					++effect;
				}
				Buffers b;
				if (BuffersOf(a_geo, b)) {
					++bufs;
				}
				if (names.size() < 200) {
					names += std::string(names.empty() ? "" : ", ") + a_geo->name.c_str();
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}
		const auto& w = p.node ? p.node->world : RE::NiTransform();
		const auto& l = p.node ? p.node->local : RE::NiTransform();
		return fmt::format("prop {} {}: placed {} hidden {} measured {} (tries {}) box ({:.1f}, {:.1f}, {:.1f})..({:.1f}, {:.1f}, {:.1f}); local ({:.1f}, {:.1f}, {:.1f}) x{:.2f}, "
		                   "world ({:.1f}, {:.1f}, {:.1f}) x{:.2f}; {} shapes, {} tri shapes, {} not hidden, {} left out, {} lit, {} effect, {} with buffers, {} drawn last frame [{}]",
			a_id, p.model, p.placed, p.hidden, p.measured, p.tries, p.bmin.x, p.bmin.y, p.bmin.z, p.bmax.x, p.bmax.y, p.bmax.z, l.translate.x, l.translate.y, l.translate.z,
			l.scale, w.translate.x, w.translate.y, w.translate.z, w.scale, shapes, tris, shown, leftOut, lit, effect, bufs, p.drawn, names);
	}

	void Hide(Id a_id, bool a_hidden)
	{
		if (Valid(a_id)) {
			g_props[a_id].hidden = a_hidden;
		}
	}

	Look& LookOf(Id a_id)
	{
		static Look s_none;
		return Valid(a_id) ? g_props[a_id].look : (s_none = Look{});
	}

	bool FlatBounds(Id a_id, hb::Vec3& a_min, hb::Vec3& a_max)
	{
		if (!Valid(a_id)) {
			return false;
		}
		auto& p = g_props[a_id];
		TryBounds(p);
		if (!p.measured) {
			return false;
		}
		a_min = p.fmin;
		a_max = p.fmax;
		return true;
	}

	bool Bounds(Id a_id, hb::Vec3& a_min, hb::Vec3& a_max)
	{
		if (!Valid(a_id)) {
			return false;
		}
		auto& p = g_props[a_id];
		TryBounds(p);
		if (!p.measured) {
			return false;
		}
		a_min = p.bmin;
		a_max = p.bmax;
		return true;
	}

	ID3D11ShaderResourceView* Skin(Id a_id) { return Valid(a_id) ? g_props[a_id].skin : nullptr; }
	ID3D11ShaderResourceView* Texture(const char* a_path) { return SrvOfPath(a_path); }

	void SetEye(const hb::Vec3& a_eye, const hb::Vec3& a_at, float a_fovDeg, bool a_snap)
	{
		g_free = true;
		g_eyeWant = a_eye, g_lookWant = a_at, g_fovWant = a_fovDeg;
		if (a_snap) {
			g_eyeAt = a_eye, g_lookAt = a_at, g_fov = a_fovDeg;
		}
	}

	void SetShadowBox(const hb::Vec3& a_mid, float a_halfX, float a_halfY)
	{
		g_shadow[0] = static_cast<float>(a_mid.x), g_shadow[1] = static_cast<float>(a_mid.y), g_shadow[2] = static_cast<float>(a_mid.z);
		g_shadow[3] = a_halfX, g_shadow[4] = a_halfY;
	}

	namespace
	{
		std::string Lower(const char* a_s)
		{
			std::string s = a_s ? a_s : "";
			std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}
		// a weapon's blood-on-the-edge shape: named so (EdgeBlood), or wearing a texture from the game's blood folder
		bool IsBlood(RE::BSGeometry* a_geo)
		{
			if (Lower(a_geo->name.c_str()).find("edgeblood") != std::string::npos) {
				return true;
			}
			auto* prop = a_geo->GetGeometryRuntimeData().shaderProperty.get();
			if (!prop) {
				return false;
			}
			std::string tex;
			if (auto* lit = netimmerse_cast<RE::BSLightingShaderProperty*>(prop)) {
				auto* mat = static_cast<RE::BSLightingShaderMaterialBase*>(lit->material);
				auto* set = mat ? mat->textureSet.get() : nullptr;
				tex = Lower(set ? set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse) : nullptr);
			} else if (auto* efp = netimmerse_cast<RE::BSEffectShaderProperty*>(prop)) {
				auto* efm = static_cast<RE::BSEffectShaderMaterial*>(efp->material);
				tex = Lower(efm ? efm->sourceTexturePath.c_str() : nullptr);
			}
			return tex.find("\\blood\\") != std::string::npos || tex.rfind("blood\\", 0) == 0;
		}
	}

	bool Geometry(Id a_id, std::vector<double>& a_pos, std::vector<int>& a_tri, std::vector<double>* a_blood, bool a_waitBlood)
	{
		a_pos.clear(), a_tri.clear();
		if (a_blood) {
			a_blood->clear();
		}
		if (!Valid(a_id) || !g_props[a_id].node) {
			return false;
		}
		auto& p = g_props[a_id];
		bool  all = true;
		RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
			Buffers bufs;
			if (a_blood && IsBlood(a_geo)) {  // (hidden, and left out of what's drawn: read for where its blood goes)
				if (BuffersOf(a_geo, bufs)) {
					const auto id = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
					std::vector<float>         pos;
					std::vector<std::uint16_t> idx;
					if (!Render3D::GeometryResult(id, pos, idx)) {
						Render3D::RequestGeometry(id, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
						all = all && !a_waitBlood;
					} else {
						float rot[9], tr[3], sc;
						Relative(p.node->world, a_geo->world, rot, tr, sc);
						for (std::size_t k = 0; k + 2 < pos.size(); k += 3) {
							for (int i = 0; i < 3; ++i) {
								a_blood->push_back((rot[i * 3] * pos[k] + rot[i * 3 + 1] * pos[k + 1] + rot[i * 3 + 2] * pos[k + 2]) * sc + tr[i]);
							}
						}
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			if (!BuffersOf(a_geo, bufs) || !Visible(a_geo, p.node.get()) || LeftOut(p, a_geo)) {
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			// a glow (an effect shader: Dawnbreaker's sun) isn't the steel: it would make a disc the weapon's width. Nor is a
			// part dressed in an effect's texture (Miraak's sword's tentacles, coiled round its hilt and blade): still drawn
			if (auto* prop = a_geo->GetGeometryRuntimeData().shaderProperty.get(); prop) {
				if (netimmerse_cast<RE::BSEffectShaderProperty*>(prop)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				auto* lit = netimmerse_cast<RE::BSLightingShaderProperty*>(prop);
				auto* mat = lit ? static_cast<RE::BSLightingShaderMaterialBase*>(lit->material) : nullptr;
				auto* set = mat ? mat->textureSet.get() : nullptr;
				if (const char* tp = set ? set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse) : nullptr; tp && *tp) {
					std::string t = tp;
					std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					if (t.find("\\effects\\") != std::string::npos || t.rfind("effects\\", 0) == 0) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}
				}
			}
			const auto id = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
			std::vector<float>         pos;
			std::vector<std::uint16_t> idx;
			if (!Render3D::GeometryResult(id, pos, idx)) {
				Render3D::RequestGeometry(id, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
				all = false;
				return RE::BSVisit::BSVisitControl::kContinue;
			}
			float rot[9], tr[3], sc;
			Relative(p.node->world, a_geo->world, rot, tr, sc);
			const int base = static_cast<int>(a_pos.size() / 3);
			for (std::size_t k = 0; k + 2 < pos.size(); k += 3) {
				const float v[3] = { pos[k], pos[k + 1], pos[k + 2] };
				for (int i = 0; i < 3; ++i) {
					a_pos.push_back((rot[i * 3] * v[0] + rot[i * 3 + 1] * v[1] + rot[i * 3 + 2] * v[2]) * sc + tr[i]);
				}
			}
			for (auto i : idx) {
				a_tri.push_back(base + i);
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		return all && !a_pos.empty();
	}

	namespace
	{
		hb::Quat QuatOf(const float* m)
		{
			hb::Quat     q;
			const double tr = m[0] + m[4] + m[8];
			if (tr > 0) {
				const double k = std::sqrt(tr + 1.0) * 2;
				q = { 0.25 * k, (m[7] - m[5]) / k, (m[2] - m[6]) / k, (m[3] - m[1]) / k };
			} else if (m[0] > m[4] && m[0] > m[8]) {
				const double k = std::sqrt(1.0 + m[0] - m[4] - m[8]) * 2;
				q = { (m[7] - m[5]) / k, 0.25 * k, (m[1] + m[3]) / k, (m[2] + m[6]) / k };
			} else if (m[4] > m[8]) {
				const double k = std::sqrt(1.0 + m[4] - m[0] - m[8]) * 2;
				q = { (m[2] - m[6]) / k, (m[1] + m[3]) / k, 0.25 * k, (m[5] + m[7]) / k };
			} else {
				const double k = std::sqrt(1.0 + m[8] - m[0] - m[4]) * 2;
				q = { (m[3] - m[1]) / k, (m[2] + m[6]) / k, (m[5] + m[7]) / k, 0.25 * k };
			}
			q.Normalize();
			return q;
		}

		int Dominant(const Prop::SkinShape& a_s, std::size_t a_k)
		{
			int   best = -1;
			float bw = 0.0f;
			for (int j = 0; j < 4; ++j) {
				if (a_s.bi[a_k][j] >= 0 && a_s.bw[a_k][j] > bw) {
					bw = a_s.bw[a_k][j];
					best = a_s.bi[a_k][j];
				}
			}
			return best;
		}

		void KeepTris(Prop& a_p)
		{
			for (auto& ss : a_p.skins) {
				auto kept = std::make_shared<std::vector<std::uint16_t>>();
				for (std::size_t t = 0; t + 2 < ss.idx.size(); t += 3) {
					bool drop = false;
					for (int c = 0; c < 3; ++c) {
						const std::size_t v = ss.idx[t + c];
						const int         d = v < ss.vertexCount ? Dominant(ss, v) : -1;
						drop |= std::find(a_p.dropBones.begin(), a_p.dropBones.end(), d) != a_p.dropBones.end();
					}
					if (!drop) {
						kept->insert(kept->end(), ss.idx.begin() + t, ss.idx.begin() + t + 3);
					}
				}
				ss.kept = kept;
			}
		}

		// Its bones (their bind places) and each shape's weights and bind vertices, once its vertices are back
		bool BuildSkin(Prop& a_p)
		{
			auto* root = a_p.node.get();
			const std::size_t nb = a_p.bones.size();
			a_p.boneParent.assign(nb, -1);
			a_p.boneBind.resize(nb);
			a_p.boneLocal.resize(nb);
			for (std::size_t b = 0; b < nb; ++b) {
				for (auto* o = a_p.bones[b]->parent; o && o != root; o = o->parent) {
					const auto it = std::find(a_p.bones.begin(), a_p.bones.end(), o);
					if (it != a_p.bones.end()) {
						a_p.boneParent[b] = static_cast<int>(it - a_p.bones.begin());
						break;
					}
				}
				a_p.boneBind[b] = ModelOf(a_p.bones[b], root);
			}
			for (std::size_t b = 0; b < nb; ++b) {
				const int pr = a_p.boneParent[b];
				a_p.boneLocal[b] = pr >= 0 ? Mul(Inv(a_p.boneBind[pr]), a_p.boneBind[b]) : a_p.boneBind[b];
			}
			int shapeIndex = -1;
			int fromData = 0, fromVerts = 0;
			RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* a_geo) {
				++shapeIndex;
				Prop::SkinShape* ss = nullptr;
				for (auto& x : a_p.skins) {
					if (x.shapeIndex == shapeIndex) {
						ss = &x;
					}
				}
				auto* si = a_geo ? a_geo->GetGeometryRuntimeData().skinInstance.get() : nullptr;
				auto* sd = si ? si->skinData.get() : nullptr;
				if (!ss || !sd || !si->bones) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				const std::uint32_t n = (std::min)(ss->vertexCount, static_cast<std::uint32_t>(ss->raw.size() / (std::max)(1u, ss->stride)));
				ss->vertexCount = n;
				const std::uint32_t nbn = sd->GetBoneCount();
				std::vector<int>    gidx(nbn, -1);
				std::vector<Xf>     bindSkin(nbn);
				for (std::uint32_t i = 0; i < nbn; ++i) {
					const auto it = std::find(a_p.bones.begin(), a_p.bones.end(), si->bones[i]);
					gidx[i] = it != a_p.bones.end() ? static_cast<int>(it - a_p.bones.begin()) : -1;
					bindSkin[i] = gidx[i] >= 0 ? Mul(a_p.boneBind[gidx[i]], XfOf(sd->GetBoneDataSkinToBone(i))) : Xf{};
				}
				// the weights: the skin's own lists, or (where those were left out) each vertex's in its data
				std::vector<std::vector<std::pair<int, float>>> W(n);
				for (std::uint32_t i = 0; i < nbn; ++i) {
					const auto* vd = sd->GetBoneDataBoneVertData(i);
					const auto  cnt = sd->GetBoneDataVerts(i);
					for (std::uint32_t k = 0; vd && k < cnt; ++k) {
						if (vd[k].vert < n && vd[k].weight > 0.0f) {
							W[vd[k].vert].push_back({ static_cast<int>(i), vd[k].weight });
						}
					}
				}
				bool any = false;
				for (const auto& w : W) {
					any |= !w.empty();
				}
				const auto flags = static_cast<std::uint16_t>(ss->desc >> 44);
				if (any) {
					++fromData;
				} else if (flags & (1 << 6)) {
					++fromVerts;
					const UINT  so = static_cast<UINT>((ss->desc >> 26) & 0x3C);
					auto*       part = si->skinPartition.get();
					const auto* p0 = part && part->numPartitions == 1 ? &part->partitions[0] : nullptr;
					for (std::uint32_t k = 0; k < n; ++k) {
						const auto*   v = ss->raw.data() + static_cast<std::size_t>(k) * ss->stride + so;
						std::uint16_t hw[4];
						std::memcpy(hw, v, 8);
						for (int j = 0; j < 4; ++j) {
							int bix = v[8 + j];
							if (p0 && p0->bones && bix < p0->numBones) {
								bix = p0->bones[bix];
							}
							const float w = HalfF(hw[j]);
							if (w > 0.0f && bix < static_cast<int>(nbn)) {
								W[k].push_back({ bix, w });
							}
						}
					}
				}
				ss->bi.assign(n, { -1, -1, -1, -1 });
				ss->bw.assign(n, { 0, 0, 0, 0 });
				ss->P.assign(n * 3, 0.0f);
				ss->N.assign(n * 3, 0.0f);
				ss->T.assign(n * 3, 0.0f);
				ss->B.assign(n * 3, 0.0f);
				const UINT po = static_cast<UINT>((ss->desc >> 2) & 0x3C), no = static_cast<UINT>((ss->desc >> 14) & 0x3C), to = static_cast<UINT>((ss->desc >> 18) & 0x3C);
				const bool hasN = (flags & 8) != 0, hasT = (flags & 16) != 0;
				auto       dec = [](std::uint8_t b) { return b / 255.0f * 2.0f - 1.0f; };
				for (std::uint32_t k = 0; k < n; ++k) {
					auto& w = W[k];
					std::sort(w.begin(), w.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
					if (w.size() > 4) {
						w.resize(4);
					}
					float tot = 0.0f;
					for (const auto& e : w) {
						tot += e.second;
					}
					const auto* v = ss->raw.data() + static_cast<std::size_t>(k) * ss->stride;
					float       pos[3], nrm[3]{ 0, 0, 1 }, tan[3]{ 1, 0, 0 }, bit[3]{ 0, 1, 0 };
					if (ss->full) {
						std::memcpy(pos, v + po, 12);
						std::memcpy(&bit[0], v + po + 12, 4);
					} else {
						std::uint16_t h[4];
						std::memcpy(h, v + po, 8);
						pos[0] = HalfF(h[0]), pos[1] = HalfF(h[1]), pos[2] = HalfF(h[2]), bit[0] = HalfF(h[3]);
					}
					if (hasN) {
						nrm[0] = dec(v[no]), nrm[1] = dec(v[no + 1]), nrm[2] = dec(v[no + 2]), bit[1] = dec(v[no + 3]);
					}
					if (hasT) {
						tan[0] = dec(v[to]), tan[1] = dec(v[to + 1]), tan[2] = dec(v[to + 2]), bit[2] = dec(v[to + 3]);
					}
					float P[3]{}, M[9]{};
					for (std::size_t j = 0; j < w.size(); ++j) {
						const float f = tot > 0 ? w[j].second / tot : 0.0f;
						const Xf&   m = bindSkin[w[j].first];
						float       q[3];
						Apply(m, pos, q);
						for (int i = 0; i < 3; ++i) {
							P[i] += q[i] * f;
						}
						for (int i = 0; i < 9; ++i) {
							M[i] += m.r[i] * f;
						}
						ss->bi[k][j] = gidx[w[j].first];
						ss->bw[k][j] = f;
					}
					if (w.empty()) {
						std::memcpy(P, pos, sizeof(P));
						M[0] = M[4] = M[8] = 1.0f;
					}
					std::memcpy(&ss->P[k * 3], P, sizeof(P));
					for (auto [src, dst] : { std::pair{ nrm, &ss->N[k * 3] }, std::pair{ tan, &ss->T[k * 3] }, std::pair{ bit, &ss->B[k * 3] } }) {
						float o[3];
						for (int i = 0; i < 3; ++i) {
							o[i] = M[i * 3] * src[0] + M[i * 3 + 1] * src[1] + M[i * 3 + 2] * src[2];
						}
						const float l = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
						for (int i = 0; i < 3; ++i) {
							dst[i] = l > 1e-6f ? o[i] / l : 0.0f;
						}
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			a_p.skins.erase(std::remove_if(a_p.skins.begin(), a_p.skins.end(), [](const auto& x) { return x.P.empty(); }), a_p.skins.end());
			KeepTris(a_p);
			spdlog::info("{}: skinned, {} bones, {} shape(s) (weights from the skin {}, from its vertices {})", a_p.model, nb, a_p.skins.size(), fromData, fromVerts);
			return !a_p.skins.empty();
		}
	}

	bool Skin(Id a_id, SkinInfo& a_out)
	{
		if (!Valid(a_id) || !g_props[a_id].node) {
			return false;
		}
		auto& p = g_props[a_id];
		if (p.skinState == 3) {
			return false;
		}
		if (p.skinState == 0) {
			p.skins.clear();
			p.bones.clear();
			int shapeIndex = -1;
			RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
				++shapeIndex;
				auto* si = a_geo ? a_geo->GetGeometryRuntimeData().skinInstance.get() : nullptr;
				Buffers bufs;
				if (!si || !si->skinData || !si->bones || !BuffersOf(a_geo, bufs) || LeftOut(p, a_geo)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				Prop::SkinShape ss;
				ss.shapeIndex = shapeIndex;
				ss.desc = bufs.desc;
				ss.stride = static_cast<std::uint32_t>(bufs.desc & 0xF) * 4;
				ss.vertexCount = bufs.vertexCount;
				const auto fl = static_cast<std::uint16_t>(bufs.desc >> 44);
				{
					// full precision positions take 16 bytes (as the renderer decides it)
					UINT next = ss.stride;
					for (int attr : { 1, 3, 4, 5 }) {
						if (fl & (1 << attr)) {
							next = (std::min)(next, static_cast<UINT>((bufs.desc >> (4 * attr + 2)) & 0x3C));
						}
					}
					ss.full = (fl & 0x400) != 0 || next >= 16;
				}
				ss.gid = (reinterpret_cast<std::uint64_t>(bufs.vb) ^ (static_cast<std::uint64_t>(bufs.vertexCount) << 48) ^ (bufs.desc * 0x9E3779B97F4A7C15ull)) + 0x5157;
				Render3D::RequestGeometry(ss.gid, bufs.vb, bufs.ib, bufs.desc, bufs.vertexCount, bufs.indexCount, bufs.rawV, bufs.rawI);
				// more than one partition: each one's triangles (into the same vertices)
				if (auto* part = si->skinPartition.get(); part && part->numPartitions > 1) {
					for (std::uint32_t k = 1; k < part->numPartitions; ++k) {
						auto* bd = part->partitions[k].buffData;
						if (!bd || !bd->vertexBuffer || !bd->indexBuffer) {
							continue;
						}
						const std::uint64_t g = ss.gid + 0x9E3779B9ull * (k + 1);
						Render3D::RequestGeometry(g, reinterpret_cast<::ID3D11Buffer*>(bd->vertexBuffer), reinterpret_cast<::ID3D11Buffer*>(bd->indexBuffer), bufs.desc, bufs.vertexCount,
							static_cast<std::uint32_t>(part->partitions[k].triangles) * 3, bd->rawVertexData, bd->rawIndexData);
						ss.moreGids.push_back(g);
					}
				}
				p.skins.push_back(std::move(ss));
				for (std::uint32_t i = 0; i < si->skinData->GetBoneCount(); ++i) {
					auto* b = si->bones[i];
					if (b && std::find(p.bones.begin(), p.bones.end(), b) == p.bones.end()) {
						p.bones.push_back(b);
					}
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			if (p.skins.empty() || p.bones.empty()) {
				spdlog::info("{}: not skinned (nothing to bend)", p.model);
				p.skinState = 3;
				return false;
			}
			p.skinState = 1;
			p.skinTries = 0;
		}
		if (p.skinState == 1) {
			for (auto& ss : p.skins) {
				if (!ss.raw.empty()) {
					continue;
				}
				std::vector<float>         pos;
				std::vector<std::uint16_t> idx;
				bool                       all = Render3D::GeometryResult(ss.gid, pos, idx);
				std::vector<std::uint16_t> more;
				for (const auto g : ss.moreGids) {
					std::vector<std::uint16_t> i2;
					if (Render3D::GeometryResult(g, pos, i2)) {
						more.insert(more.end(), i2.begin(), i2.end());
					} else {
						all = false;
					}
				}
				if (!all || !Render3D::GeometryRaw(ss.gid, ss.raw)) {
					ss.raw.clear();
					if (++p.skinTries > 900) {
						spdlog::warn("{}: its skinned mesh never came back from the graphics card", p.model);
						p.skinState = 3;
					}
					return false;
				}
				ss.idx = std::move(idx);
				ss.idx.insert(ss.idx.end(), more.begin(), more.end());
			}
			p.skinState = BuildSkin(p) ? 2 : 3;
			if (p.skinState != 2) {
				return false;
			}
		}
		a_out = {};
		for (std::size_t b = 0; b < p.bones.size(); ++b) {
			a_out.names.emplace_back(p.bones[b]->name.c_str() ? p.bones[b]->name.c_str() : "");
			a_out.parent.push_back(p.boneParent[b]);
			const auto& l = p.boneLocal[b];
			a_out.t.push_back({ l.t[0], l.t[1], l.t[2] });
			a_out.q.push_back(QuatOf(l.r));
		}
		for (const auto& ss : p.skins) {
			for (std::uint32_t k = 0; k < ss.vertexCount; ++k) {
				a_out.verts.push_back({ ss.P[k * 3], ss.P[k * 3 + 1], ss.P[k * 3 + 2] });
				a_out.dom.push_back(Dominant(ss, k));
			}
		}
		return true;
	}

	void SetSkinPose(Id a_id, const std::vector<hb::Vec3>& a_t, const std::vector<hb::Quat>& a_q)
	{
		if (!Valid(a_id)) {
			return;
		}
		auto& p = g_props[a_id];
		if (a_t.size() != p.bones.size() || a_q.size() != p.bones.size()) {
			p.pose.clear();
			return;
		}
		p.pose.resize(a_t.size());
		for (std::size_t b = 0; b < a_t.size(); ++b) {
			const auto& q = a_q[b];
			const double w = q.w, x = q.x, y = q.y, z = q.z;
			float*       m = p.pose[b].r;
			m[0] = static_cast<float>(1 - 2 * (y * y + z * z)), m[1] = static_cast<float>(2 * (x * y - w * z)), m[2] = static_cast<float>(2 * (x * z + w * y));
			m[3] = static_cast<float>(2 * (x * y + w * z)), m[4] = static_cast<float>(1 - 2 * (x * x + z * z)), m[5] = static_cast<float>(2 * (y * z - w * x));
			m[6] = static_cast<float>(2 * (x * z - w * y)), m[7] = static_cast<float>(2 * (y * z + w * x)), m[8] = static_cast<float>(1 - 2 * (x * x + y * y));
			p.pose[b].t[0] = static_cast<float>(a_t[b].x), p.pose[b].t[1] = static_cast<float>(a_t[b].y), p.pose[b].t[2] = static_cast<float>(a_t[b].z);
			p.pose[b].s = p.boneBind.size() > b ? p.boneBind[b].s : 1.0f;
		}
	}

	void DropBoneTris(Id a_id, const std::vector<int>& a_bones)
	{
		if (!Valid(a_id)) {
			return;
		}
		auto& p = g_props[a_id];
		p.dropBones = a_bones;
		KeepTris(p);
	}

	void SetCamera(const hb::Vec3& a_target, float a_dist, bool a_snap)
	{
		g_free = false;
		g_camWant = a_target;
		g_camDistWant = a_dist;
		if (a_snap) {
			g_camAt = a_target;
			g_camDist = a_dist;
		}
	}

	void SetHaze(const hb::Vec3& a_pos, float a_amount)
	{
		g_hazePos = a_pos;
		g_haze = a_amount;
	}

	void SetFire(const hb::Vec3& a_pos, float a_heat)
	{
		g_firePos = a_pos;
		g_fireHeat = a_heat;
	}

	void SetSprites(std::vector<Render3D::Sprite>&& a_sprites) { g_sprites = std::move(a_sprites); }
	void SetMeshes(std::vector<Render3D::Item>&& a_items) { g_meshes = std::move(a_items); }
	void SetFx(std::vector<Render3D::FxVert>&& a_max, std::vector<Render3D::FxVert>&& a_add, float a_gainMax, float a_gainAdd)
	{
		g_fxMax = std::move(a_max);
		g_fxAdd = std::move(a_add);
		g_fxGain[0] = a_gainMax;
		g_fxGain[1] = a_gainAdd;
	}
	void SetFxTextures(ID3D11ShaderResourceView* a_glow, ID3D11ShaderResourceView* a_flame, ID3D11ShaderResourceView* a_candle, ID3D11ShaderResourceView* a_swirl)
	{
		g_fxTex[0] = a_glow;
		g_fxTex[1] = a_flame;
		g_fxTex[2] = a_candle;
		g_fxTex[3] = a_swirl;
	}
	void SetTone(float a_exposure, float a_bloom, bool a_preview)
	{
		g_exposure = a_exposure;
		g_bloom = a_bloom;
		g_previewTone = a_preview;
	}
	void SetFireColor(float a_r, float a_g, float a_b, float a_reach) { g_fireCol[0] = a_r, g_fireCol[1] = a_g, g_fireCol[2] = a_b, g_fireReach = a_reach; }
	void SetPlace(const Render3D::Frame& a_place)
	{
		g_place.own = a_place.own;
		std::memcpy(g_place.backdrop, a_place.backdrop, sizeof(g_place.backdrop));
		g_place.fog = a_place.fog;
		std::memcpy(g_place.fogColor, a_place.fogColor, sizeof(g_place.fogColor));
		std::memcpy(g_place.keyColor, a_place.keyColor, sizeof(g_place.keyColor));
		std::memcpy(g_place.keyDir, a_place.keyDir, sizeof(g_place.keyDir));
		std::memcpy(g_place.sky, a_place.sky, sizeof(g_place.sky));
		std::memcpy(g_place.ground, a_place.ground, sizeof(g_place.ground));
		std::memcpy(g_place.lamp, a_place.lamp, sizeof(g_place.lamp));
		std::memcpy(g_place.lampColor, a_place.lampColor, sizeof(g_place.lampColor));
	}

	bool Project(const hb::Vec3& a_p, float& a_sx, float& a_sy)
	{
		if (!g_placed) {
			return false;
		}
		const float x = static_cast<float>(a_p.x), y = static_cast<float>(a_p.y), z = static_cast<float>(a_p.z);
		const float cx = g_vp[0] * x + g_vp[1] * y + g_vp[2] * z + g_vp[3];
		const float cy = g_vp[4] * x + g_vp[5] * y + g_vp[6] * z + g_vp[7];
		const float cw = g_vp[12] * x + g_vp[13] * y + g_vp[14] * z + g_vp[15];
		if (cw <= 0.01f) {
			return false;
		}
		a_sx = (cx / cw * 0.5f + 0.5f) * g_screenW;
		a_sy = (0.5f - cy / cw * 0.5f) * g_screenH;
		return std::isfinite(a_sx) && std::isfinite(a_sy);
	}

	bool Unproject(float a_sx, float a_sy, double a_planeZ, double& a_x, double& a_y)
	{
		if (!g_placed) {
			return false;
		}
		// the ray from the eye through the pixel, onto the plane z = a_planeZ
		const float aspect = g_screenW / (std::max)(1.0f, g_screenH);
		const float nx = (a_sx / g_screenW * 2.0f - 1.0f) * g_th * aspect;
		const float ny = (1.0f - a_sy / g_screenH * 2.0f) * g_th;
		const double d[3] = { g_fwd[0] + g_right[0] * nx + g_up[0] * ny, g_fwd[1] + g_right[1] * nx + g_up[1] * ny, g_fwd[2] + g_right[2] * nx + g_up[2] * ny };
		if (std::abs(d[2]) < 1e-6) {
			return false;
		}
		const double t = (a_planeZ - g_eye[2]) / d[2];
		if (t <= 0.0) {
			return false;
		}
		a_x = g_eye[0] + d[0] * t;
		a_y = g_eye[1] + d[1] * t;
		return true;
	}

	float PixelsPerUnit(const hb::Vec3& a_at)
	{
		float ax = 0, ay = 0, bx = 0, by = 0;
		if (!Project(a_at, ax, ay) || !Project({ a_at.x + 1.0, a_at.y, a_at.z }, bx, by)) {
			return 10.0f;
		}
		return std::hypot(bx - ax, by - ay);
	}

	void Update(float a_dt)
	{
		if (!g_open || !g_root) {
			return;
		}
		Camera(a_dt);
		RE::NiUpdateData ud;
		g_root->Update(ud);

		Render3D::Frame f;
		f.show = true;
		const float since = std::chrono::duration<float>(std::chrono::steady_clock::now() - g_shownAt).count();
		f.blur = std::clamp(since / 0.4f, 0.0f, 1.0f);
		f.reveal = std::clamp((since - 0.1f) / 0.6f, 0.0f, 1.0f);
		std::memcpy(f.viewProj, g_vp, sizeof(g_vp));
		std::memcpy(f.camPos, g_eye, sizeof(g_eye));
		std::memcpy(f.camRight, g_right, sizeof(g_right));
		std::memcpy(f.camUp, g_up, sizeof(g_up));
		f.shadowCenter[0] = g_shadow[0];
		f.shadowCenter[1] = g_shadow[1];
		f.shadowCenter[2] = g_shadow[2];
		f.shadowHalf[0] = g_shadow[3];
		f.shadowHalf[1] = g_shadow[4];
		f.fire[0] = static_cast<float>(g_firePos.x);
		f.fire[1] = static_cast<float>(g_firePos.y);
		f.fire[2] = static_cast<float>(g_firePos.z);
		// the fire's glow: reaching further and brighter as it grows (onto the pot, the board, the dough)
		f.fire[3] = g_fireReach > 0.0f ? g_fireReach : 40.0f + 40.0f * std::clamp(g_fireHeat, 0.0f, 1.3f);
		const float fh = std::clamp(g_fireHeat, 0.0f, 1.4f);
		f.fireColor[0] = g_fireCol[0] * fh * 2.2f;
		f.fireColor[1] = g_fireCol[1] * fh * 2.2f;
		f.fireColor[2] = g_fireCol[2] * fh * 2.2f;
		f.fireHeat = fh;
		f.haze[0] = static_cast<float>(g_hazePos.x);
		f.haze[1] = static_cast<float>(g_hazePos.y);
		f.haze[2] = static_cast<float>(g_hazePos.z);
		f.haze[3] = g_haze;
		f.sprites = g_sprites;
		f.fxMax = g_fxMax;
		f.fxAdd = g_fxAdd;
		std::memcpy(f.fxTex, g_fxTex, sizeof(f.fxTex));
		std::memcpy(f.fxGain, g_fxGain, sizeof(f.fxGain));
		f.bloom = g_bloom;
		f.previewTone = g_previewTone;
		f.exposure = g_exposure;
		if (g_place.own) {
			f.own = true;
			std::memcpy(f.backdrop, g_place.backdrop, sizeof(f.backdrop));
			f.fog = g_place.fog;
			std::memcpy(f.fogColor, g_place.fogColor, sizeof(f.fogColor));
			std::memcpy(f.keyColor, g_place.keyColor, sizeof(f.keyColor));
			std::memcpy(f.keyDir, g_place.keyDir, sizeof(f.keyDir));
			std::memcpy(f.sky, g_place.sky, sizeof(f.sky));
			std::memcpy(f.ground, g_place.ground, sizeof(f.ground));
			std::memcpy(f.lamp, g_place.lamp, sizeof(f.lamp));
			std::memcpy(f.lampColor, g_place.lampColor, sizeof(f.lampColor));
		}
		for (auto& p : g_props) {
			if (!p.used || !p.placed || p.hidden || !p.node) {
				continue;
			}
			p.drawn = 0;
			TryBounds(p);
			if (p.part != 0 && !p.measured) {
				continue;  // (split, but not yet)
			}
			int shapeIndex = -1;
			RE::BSVisit::TraverseScenegraphGeometries(p.node.get(), [&](RE::BSGeometry* a_geo) {
				++shapeIndex;
				auto* tri = a_geo ? a_geo->AsTriShape() : nullptr;
				if (!tri || (!p.relaxed && !Visible(a_geo, p.node.get())) || LeftOut(p, a_geo)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				if (p.look.onlyFlat && p.measured && p.flatIndex >= 0 && shapeIndex != p.flatIndex) {
					return RE::BSVisit::BSVisitControl::kContinue;  // (its bowl)
				}
				if (p.look.hideFlat && p.measured && p.flatIndex >= 0 && shapeIndex == p.flatIndex) {
					return RE::BSVisit::BSVisitControl::kContinue;  // (the stew modelled in a game pot)
				}
				auto& gd = a_geo->GetGeometryRuntimeData();
				auto* rd = gd.rendererData;
				auto* prop = gd.shaderProperty.get();
				auto* lit = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
				auto* mat = lit ? static_cast<RE::BSLightingShaderMaterialBase*>(lit->material) : nullptr;
				// relaxed: a part with an effect shader is drawn too, by its own texture
				auto* efp = !mat && p.relaxed && prop ? netimmerse_cast<RE::BSEffectShaderProperty*>(prop) : nullptr;
				auto* efm = efp ? static_cast<RE::BSEffectShaderMaterial*>(efp->material) : nullptr;
				Buffers bufs;
				(void)rd;
				if ((!mat && !efm) || !BuffersOf(a_geo, bufs)) {
					return RE::BSVisit::BSVisitControl::kContinue;
				}
				Render3D::Item it;
				it.vb = bufs.vb;
				it.ib = bufs.ib;
				it.desc = bufs.desc;
				it.indexCount = bufs.indexCount;
				if (p.part != 0) {
					// only this part's triangles (nothing of it in this shape: the shape isn't drawn)
					bool found = false;
					for (const auto& [si, ib, n] : p.partIb) {
						if (si == shapeIndex) {
							it.ib = ib;
							it.indexCount = n;
							found = true;
						}
					}
					if (!found) {
						return RE::BSVisit::BSVisitControl::kContinue;
					}
				}
				it.vertexCount = bufs.vertexCount;
				it.name = a_geo->name.c_str();
				const Prop::SkinShape* sk = nullptr;
				if (p.skinState == 2) {
					for (const auto& ss : p.skins) {
						if (ss.shapeIndex == shapeIndex) {
							sk = &ss;
						}
					}
				}
				if (sk) {
					// bent by its bones (our own vertices, in the prop's own space)
					it.dynVerts = SkinVerts(p, *sk);
					it.dynIdx = sk->kept;
					it.dynKey = (static_cast<std::uint64_t>(&p - g_props.data()) << 16) + static_cast<std::uint64_t>(shapeIndex) + 0x5EED0000ull;
					it.desc = sk->desc;
					it.indexCount = static_cast<std::uint32_t>(sk->kept ? sk->kept->size() : 0);
				}
				// The geometry's place, with the prop's stretches: along its own axes (inside its rotation) and along the
				// lab's (outside it). One matrix, not a pure rotation: world = W R S (rel) * s + t.
				{
					float rel[9], relPos[3], relScale = 1.0f;
					Relative(p.node->world, a_geo->world, rel, relPos, relScale);
					const auto& pw = p.node->world;
					const float ps = pw.scale;
					float       m[9];
					for (int r = 0; r < 3; ++r) {
						for (int c = 0; c < 3; ++c) {
							float v = 0.0f;
							for (int k = 0; k < 3; ++k) {
								v += pw.rotate.entry[r][k] * p.scale3[k] * rel[k * 3 + c];
							}
							m[r * 3 + c] = p.world3[r] * v * relScale * ps;
						}
					}
					float t[3];
					for (int r = 0; r < 3; ++r) {
						float v = 0.0f;
						for (int k = 0; k < 3; ++k) {
							v += pw.rotate.entry[r][k] * p.scale3[k] * relPos[k];
						}
						t[r] = p.world3[r] * v * ps;
					}
					std::memcpy(it.rot, m, sizeof(m));
					it.pos[0] = pw.translate.x + t[0];
					it.pos[1] = pw.translate.y + t[1];
					it.pos[2] = pw.translate.z + t[2];
					it.scale = 1.0f;
					if (sk) {
						for (int r = 0; r < 3; ++r) {
							for (int c = 0; c < 3; ++c) {
								it.rot[r * 3 + c] = pw.rotate.entry[r][c] * ps;
							}
						}
						it.pos[0] = pw.translate.x, it.pos[1] = pw.translate.y, it.pos[2] = pw.translate.z;
					}
				}
				auto* set = mat ? mat->textureSet.get() : nullptr;
				it.diffuse = mat ? SrvOf(mat->diffuseTexture.get()) : SrvOf(efm->sourceTexture.get());
				if (!it.diffuse && set) {
					it.diffuse = SrvOfPath(set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse));
				}
				if (!it.diffuse && efm && efm->sourceTexturePath.c_str() && *efm->sourceTexturePath.c_str()) {
					it.diffuse = SrvOfPath(efm->sourceTexturePath.c_str());
				}
				// the form's own textures for this shape (the game's stews share one mesh, told apart this way)
				for (const auto& sw : p.swaps) {
					const bool named = !sw.shape.empty() && _stricmp(sw.shape.c_str(), a_geo->name.c_str()) == 0;
					if (named || (sw.shape.empty() && sw.index == shapeIndex)) {
						if (auto* d = SrvOfPath(sw.diffuse.c_str())) {
							it.diffuse = d;
							// a swapped texture's alpha needn't be what the shape's own material cuts by (the game's
							// cabbage wore one and vanished): no cut-out on it
							it.test = false;
							it.blend = false;
						}
						if (auto* n = SrvOfPath(sw.normal.c_str())) {
							it.normal = n;
						}
					}
				}
				if (!p.skin && it.diffuse) {
					p.skin = it.diffuse;
				}
				if (mat) {
					it.normal = SrvOf(mat->normalTexture.get());
					if (!it.normal && set) {
						it.normal = SrvOfPath(set->GetTexturePath(RE::BSTextureSet::Texture::kNormal));
					}
					if (mat->GetFeature() == RE::BSShaderMaterial::Feature::kEnvironmentMap) {
						auto* env = static_cast<RE::BSLightingShaderMaterialEnvmap*>(mat);
						it.env = SrvOf(env->envTexture.get());
						it.envMask = SrvOf(env->envMaskTexture.get());
						it.envScale = env->envMapScale;
					}
					const bool specular = lit->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kSpecular);
					it.specColor[0] = mat->specularColor.red;
					it.specColor[1] = mat->specularColor.green;
					it.specColor[2] = mat->specularColor.blue;
					it.specScale = specular ? mat->specularColorScale : 0.0f;
					it.gloss = mat->specularPower;
					it.alpha = mat->materialAlpha;
				} else {
					it.specScale = 0.0f;
					it.gloss = 10.0f;
					it.alpha = 1.0f;
				}
				if (auto* ap = gd.alphaProperty.get()) {
					it.blend = ap->GetAlphaBlending();
					it.test = ap->GetAlphaTesting();
					it.alphaRef = ap->alphaThreshold / 255.0f;
				}
				const auto& lk = p.look;
				if (lk.skin) {
					it.diffuse = lk.skin;
					it.normal = nullptr;
				}
				std::memcpy(it.tint, lk.tint, sizeof(it.tint));
				std::memcpy(it.lift, lk.lift, sizeof(it.lift));
				std::memcpy(it.emissive, lk.emissive, sizeof(it.emissive));
				if (!lk.shapeGlow.empty()) {
					std::string nm = a_geo->name.c_str();
					std::transform(nm.begin(), nm.end(), nm.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
					for (const auto& sg : lk.shapeGlow) {
						if (nm.find(sg.word) != std::string::npos) {
							for (int k = 0; k < 3; ++k) {
								it.emissive[k] += sg.rgb[k];
							}
						}
					}
				}
				std::memcpy(it.clips, lk.clips, sizeof(it.clips));
				std::memcpy(it.flesh, lk.flesh, sizeof(it.flesh));
				std::memcpy(it.shape, lk.shape, sizeof(it.shape));
				std::memcpy(it.uv, lk.uv, sizeof(it.uv));
				it.cookMode = lk.cookMode;
				if (it.cookMode == 3 && set) {  // (a part in an effect's texture isn't the steel: Miraak's sword's tentacles)
					if (const char* tp = set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse); tp && *tp) {
						std::string t = tp;
						std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
						if (t.find("\\effects\\") != std::string::npos || t.rfind("effects\\", 0) == 0) {
							it.cookMode = 0;
						}
					}
				}
				std::memcpy(it.cook, lk.cook, sizeof(it.cook));
				std::memcpy(it.cookAxis, lk.cookAxis, sizeof(it.cookAxis));
				std::memcpy(it.cookRef, lk.cookRef, sizeof(it.cookRef));
				it.shadow = lk.shadow;
				it.fleshTex = lk.fleshTex;
				it.sear = lk.sear;
				it.unshadowed = lk.unshadowed;
				std::memcpy(it.hollow, lk.hollow, sizeof(it.hollow));
				it.hollowDepth = lk.hollowDepth;
				std::memcpy(it.fx, lk.fx, sizeof(it.fx));
				std::memcpy(it.spot, lk.spot, sizeof(it.spot));
				std::memcpy(it.edge, lk.edge, sizeof(it.edge));
				std::memcpy(it.faces, lk.faces, sizeof(it.faces));
				std::memcpy(it.fx2, lk.fx2, sizeof(it.fx2));
				std::memcpy(it.glass, lk.glass, sizeof(it.glass));
				if (lk.glass[3] > 0.5f) {
					it.blend = true;
					it.test = false;
					it.shadow = false;
				}
				if (lk.alpha < 0.999f) {
					it.alpha = lk.alpha;
					it.blend = true;
					it.fade = true;
					it.test = false;
					it.shadow = false;
				}
				f.items.push_back(std::move(it));
				++p.drawn;
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}
		for (const auto& m : g_meshes) {
			f.items.push_back(m);
		}
		Render3D::Submit(std::move(f));
	}
}
