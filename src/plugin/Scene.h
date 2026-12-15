// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include "../sim/Math.h"
#include "Render3D.h"

// The lab's 3D: a little scene of its own (not in the world), drawn by Render3D over the paused, blurred game.
// Everything in it is a "prop": a copy of a mesh (ours, or the game's own food), placed in lab space (game units,
// z up, the worktop at z = 0, the same as src/sim/Lab.h), with how it should look (tinted, browned, cut).
// The menu that pauses the game while you cook lives here too.
namespace Scene
{
	using Id = int;

	struct Look
	{
		float tint[3]{ 1, 1, 1 };
		float lift[4]{};
		float emissive[3]{};
		float clips[6][4]{};  // world planes: n.p > d isn't drawn (n = 0 for none) - a piece cut from the whole
		float flesh[4]{};     // rgb, 1: where it's cut, the inside shows this colour (a solid cut face)
		float shape[4][4]{};  // the whole's rough shape: middle (w: how square its ends), then its axes over its radii
		float uv[4]{ 1, 1, 0, 0 };
		int   cookMode = 0;  // see Render3D::Item
		float cook[12]{};
		float cookAxis[3]{ 1, 0, 0 };
		float cookRef[3]{ 0, 0, -1 };
		ID3D11ShaderResourceView* skin = nullptr;  // in place of its own colour texture (a piece wears its ingredient's)
		bool  shadow = true;
		ID3D11ShaderResourceView* fleshTex = nullptr;  // its inside, where it's cut (see Render3D::Item)
		bool  sear = false;     // cooks darker (meat over a fire), not golden-brown
		bool  unshadowed = false;  // takes no shadow
		bool  occludes = true;     // shades what's under and beside it (a rough ball the size of it)
		float hollow[4]{};         // a hollow it's in or is (a pot): its rim's middle and radius
		float hollowDepth = 0.0f;  // how deep the hollow is (0: none)
		float fx[4]{};             // lumps (unkneaded dough), flour dusted on, crust (blistered, uneven), wet glisten (0..1)
		float spot[4]{};           // where the flour is: middle (world), radius (0: all over)
		float fx2[4]{};            // a liquid's surface rippling (by how hard it boils), fat glinting on it (0..1)
		float alpha = 1.0f;     // below 1: see-through (blended)
		bool  onlyFlat = false; // only its flattest shape: a dish's food without its bowl
		bool  hideFlat = false; // all but its flattest shape: a pot without the food modelled in it
		// light of their own on some of its shapes (names holding the word, lower case): the enchanter's candles' wax
		struct ShapeGlow
		{
			std::string word;
			float       rgb[3]{};
		};
		std::vector<ShapeGlow> shapeGlow;
		float glass[4]{};          // fine glass: rgb its tint, w on (clear, the room reflected in it)
		float edge[36]{};          // a blade's edge for its heat colours (see Render3D::Item::edge)
		float faces[64]{};         // a mace's or warhammer's faces for theirs (see Render3D::Item::faces)
	};

	void Register();  // kDataLoaded: the menu
	void Open();      // shows the menu (pauses the game); the lab fades in
	void Close();
	bool IsOpen();

	void  Preload(const std::vector<std::string>& a_models);  // at load: the lab's meshes read in ahead
	Id    Add(const std::string& a_model);  // meshes\-relative; hidden until placed; -1 if it couldn't load
	void  Remove(Id a_id);
	void  RemoveAll();
	bool  Valid(Id a_id);
	// A texture swap, as a form's alternate textures give it: the shape named a_shape (or the a_index-th, if no name)
	// wears these instead of its own
	// Leaves out the mesh's parts whose names hold any of these (lower case): drawn and measured without them
	void  HideShapes(Id a_id, std::vector<std::string> a_words);
	// Only the mesh's parts whose names hold any of these (lower case): the game's mortar-and-pestle mesh, split in two
	void  KeepShapes(Id a_id, std::vector<std::string> a_words);
	std::vector<std::string> ShapeNames(Id a_id);  // its parts' names, lower case
	struct ShapeBox
	{
		int         index = -1;
		std::string name;  // lower case
		hb::Vec3    lo, hi;  // in its own space
	};
	std::vector<ShapeBox> ShapeBoxes(Id a_id);
	bool TopPoint(Id a_id, hb::Vec3& a_out);
	int SurfaceZ(Id a_id, double a_x, double a_y, double a_half, double a_zlo, double a_zhi, double& a_z);  // its top over a square (own space): 0 not yet, 2 known, 3 none
	int CandleTops(Id a_id, std::vector<hb::Vec3>& a_out);  // its candles' tops, from its wax or candle shapes (own space): 0 not yet, 2 known, 3 none
	std::vector<hb::Vec3> NodesStartingWith(Id a_id, const char* a_prefix);  // every node so named, its place in its own space (the candles' AddOnNodes)
	bool NodeAt(Id a_id, const char* a_name, hb::Vec3& a_out);  // a node's place in its own space (a candle's AddOnNode: its flame)  // its highest point (in its own space: a candle's wick), once the card's said  // each drawn part's box, once it's measured (else none)
	// Draws only one part of a mesh split by its pieces: 1 the bowl, 2 the pestle (the game's mortar and pestle as one
	// shape). Hidden until it's split; its bounds are the part's.
	void  SetPart(Id a_id, int a_part);
	bool  TexturePaths(Id a_id, std::string& a_diffuse, std::string& a_normal);  // its first shape's textures
	int   Drawn(Id a_id);
	std::string WhyNotDrawn(Id a_id);
	// Draws it with its hidden parts and its parts with an effect shader too (a plant's mesh that showed nothing)
	void  Relax(Id a_id);  // shape by shape, why it isn't drawn (for the log)  // how many of its parts were drawn last frame (0: it's placed but nothing of it shows)
	int   PartState(Id a_id);  // 0 working on it, 1 split, 2 couldn't be split, 3 split but the bowl has a hole
	// A dish's food texture: the diffuse of its part that isn't the bowl or plate (with the form's swaps); null till loaded
	::ID3D11ShaderResourceView* FoodTexture(Id a_id);
	void  SwapTextures(Id a_id, const std::string& a_shape, int a_index, const std::string& a_diffuse, const std::string& a_normal);
	void  Place(Id a_id, const hb::Vec3& a_pos, const hb::Quat& a_rot, float a_scale = 1.0f);
	void  Stretch(Id a_id, float a_x, float a_y, float a_z);       // along its own axes
	void  StretchWorld(Id a_id, float a_x, float a_y, float a_z);  // along the lab's axes, about its origin (fitting a mesh to a space)
	void  Hide(Id a_id, bool a_hidden);
	// For the log: what a prop is and how it stands (placed, hidden, measured, its shapes, how many were drawn)
	std::string Describe(Id a_id);
	// Shows every part the mesh has hidden: the game culls an item's world model in its shared copy (a pair of boots
	// on the enchanter's table came hidden), and each copy of it is then hidden too
	void Unhide(Id a_id);
	Look& LookOf(Id a_id);
	bool  Bounds(Id a_id, hb::Vec3& a_min, hb::Vec3& a_max);
	// its box once turned by a_rot, from its vertices (not its box's corners turned, which stand far wider and taller)
	bool  TurnedBounds(Id a_id, const hb::Quat& a_rot, hb::Vec3& a_min, hb::Vec3& a_max);
	bool  FlatBounds(Id a_id, hb::Vec3& a_min, hb::Vec3& a_max);  // its flattest shape's (the food in a dish), or the whole's  // in its own space, once the graphics card has said
	ID3D11ShaderResourceView* Skin(Id a_id);                  // its own colour texture
	ID3D11ShaderResourceView* Texture(const char* a_path);    // a texture by path (textures\...)

	// The camera: looking down at the config's tilt toward a_target from a_dist away; it eases there
	void SetCamera(const hb::Vec3& a_target, float a_dist, bool a_snap = false);
	// A free camera: from a_eye looking at a_at (eased there unless snapped); SetCamera goes back to the tilted one
	void SetEye(const hb::Vec3& a_eye, const hb::Vec3& a_at, float a_fovDeg = 38.0f, bool a_snap = false);
	// Every drawn shape's triangles, in the mesh's own space (what's hidden or left out isn't): read back from the
	// graphics card, so it takes a frame or two - false until it's all in
	// a_blood: the blood-on-the-edge shapes' vertices too (hidden till it draws blood), waited for while a_waitBlood
	bool Geometry(Id a_id, std::vector<double>& a_pos, std::vector<int>& a_tri, std::vector<double>* a_blood = nullptr, bool a_waitBlood = false);
	void SetShadowBox(const hb::Vec3& a_mid, float a_halfX, float a_halfY);  // where the key light's shadows fall (the scene's extent)
	void SetFire(const hb::Vec3& a_pos, float a_heat);  // the fire's light; heat 0 is none
	void SetHaze(const hb::Vec3& a_pos, float a_amount);  // heat shimmer rising from here; 0 is none
	void SetSprites(std::vector<Render3D::Sprite>&& a_sprites);
	void SetMeshes(std::vector<Render3D::Item>&& a_items);
	// The enchanting effects this frame (see Render3D::FxVert): the rune's strokes (brightest taken), the light added
	void SetFx(std::vector<Render3D::FxVert>&& a_max, std::vector<Render3D::FxVert>&& a_add, float a_gainMax, float a_gainAdd);
	void SetFxTextures(ID3D11ShaderResourceView* a_glow, ID3D11ShaderResourceView* a_flame, ID3D11ShaderResourceView* a_candle, ID3D11ShaderResourceView* a_swirl);
	// Exposure, and the preview's look (its bloom this strong, its filmic curve, vignette and grain)
	void SetTone(float a_exposure, float a_bloom, bool a_preview);  // drawn with the props this frame (made in code: a string, a tool)
	void SetFireColor(float a_r, float a_g, float a_b, float a_reach = 0.0f);  // the fire's light's colour (default an orange fire), how far it reaches (0: by its heat)
	// A place of its own round the lab (the smithy at night): the backdrop, fog, key light (its direction and colour),
	// sky and ground fill, and a lantern, as Render3D::Frame's own fields give them; own = false: the world blurred
	void SetPlace(const Render3D::Frame& a_place);

	// A skinned mesh (a bow, its limbs on bones): its skeleton and every vertex, read back from the graphics card (false
	// until they're in, or if it has no skin). Bones are given local to their parent bone (-1: in the mesh's own space,
	// game units); vertices in the mesh's own space as loaded, with the bone that carries most of each.
	struct SkinInfo
	{
		std::vector<std::string> names;
		std::vector<int>         parent;
		std::vector<hb::Vec3>    t;
		std::vector<hb::Quat>    q;
		std::vector<hb::Vec3>    verts;
		std::vector<int>         dom;
	};
	bool Skin(Id a_id, SkinInfo& a_out);
	// Its bones where they are now (each in the mesh's own space, by SkinInfo's order): drawn bent so, from then on
	void SetSkinPose(Id a_id, const std::vector<hb::Vec3>& a_t, const std::vector<hb::Quat>& a_q);
	// Leaves out the triangles that lie on these bones (a bow's own string, drawn rigid on it)
	void DropBoneTris(Id a_id, const std::vector<int>& a_bones);

	// Lab space <-> screen pixels
	bool  Project(const hb::Vec3& a_p, float& a_sx, float& a_sy);
	bool  Unproject(float a_sx, float a_sy, double a_planeZ, double& a_x, double& a_y);
	float PixelsPerUnit(const hb::Vec3& a_at);

	void Update(float a_dt);  // every frame, from the menu (main thread), after the cooking has moved things
}
