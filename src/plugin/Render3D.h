// Hearthenchant - enchant by hand at Skyrim's arcane enchanter.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include <array>

struct ID3D11Buffer;
struct ID3D11ShaderResourceView;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct IDXGISwapChain;

// The lab drawn by us, over the paused game (as Skyrim Yacht draws its table): our own camera and lights (a warm
// key light with soft shadows, a hemisphere fill, and the fire itself as a flickering point light), MSAA, filmic tone
// mapping, and the world behind blurred. The meshes are the game's (loaded with BSModelDB, ours and the food's own):
// we draw their vertex and index buffers and textures directly. Fire, steam, bubbles and salt are sprites.
namespace Render3D
{
	struct Item
	{
		ID3D11Buffer*             vb = nullptr;
		ID3D11Buffer*             ib = nullptr;
		std::uint64_t             desc = 0;  // BSGraphics::VertexDesc
		std::uint32_t             indexCount = 0;
		std::uint32_t             vertexCount = 0;
		std::string               name;
		float                     rot[9]{};  // world rotation (row-major), translation, uniform scale
		float                     pos[3]{};
		float                     scale = 1.0f;
		float                     scale3[3]{ 1, 1, 1 };  // and a stretch along the mesh's own axes (the pieces)
		ID3D11ShaderResourceView* diffuse = nullptr;
		ID3D11ShaderResourceView* normal = nullptr;
		ID3D11ShaderResourceView* env = nullptr;  // a cube map
		ID3D11ShaderResourceView* envMask = nullptr;
		bool                      sear = false;     // cooks darker (red meat seared), not golden
		bool                      unshadowed = false;  // takes no shadow (a pot's broth: its wall's shadow lay across it)
		ID3D11ShaderResourceView* fleshTex = nullptr;  // what's inside it, for its cut faces (an atlas: across | along)
		float                     specColor[3]{ 1, 1, 1 };
		float                     specScale = 1.0f, gloss = 30.0f, envScale = 0.0f, alpha = 1.0f, alphaRef = 0.0f;
		bool                      blend = false;
		bool                      fade = false;  // blended by its alpha alone, not its texture's (faded in)
		bool                      test = false;

		// Our touches
		float tint[3]{ 1, 1, 1 };      // multiplies the colour
		float lift[4]{};               // rgb, amount: lerps the colour toward rgb (raw dough, the broth's colour)
		float emissive[3]{};           // light of its own (embers, a burning log), linear
		float clips[6][4]{};           // planes (world): what's past n.p > d isn't drawn; n = 0 for none
		float flesh[4]{};              // rgb, on: the inside seen through a cut is drawn as a flat face this colour
		float shape[4][4]{};           // the whole's rough shape (middle, w the ends' power; axes over radii): no cut
		                               // face outside it (a leaf or a stem seen from behind isn't flesh)
		float uv[4]{ 1, 1, 0, 0 };     // uv scale and offset (a piece shows a patch of its ingredient's skin)
		int   cookMode = 0;            // 0 none, 1 all over (cook[0]), 2 by side round an axis (the spit)
		float cook[12]{};              // how browned: 0 raw, 1 golden, 1.4 dark, 1.8 black
		float cookAxis[3]{ 1, 0, 0 };  // mode 2: the axis (world), and the side that's band 0
		float cookRef[3]{ 0, 0, -1 };
		bool  shadow = true;           // casts a shadow
		float hollow[4]{};             // a hollow it's in or is (a pot): its rim's middle (world) and radius - darker
		float hollowDepth = 0.0f;      // down inside it, and toward its wall (0: none)
		bool  unlit = false;           // its texture's colour as it is (times tint), no light, no fog: a sky
		float fx[4]{};                 // lumps (unkneaded dough), flour dusted on, crust (blistered, uneven), wet glisten
		float spot[4]{};               // where the flour is (middle, radius; 0: all over)
		// a blade's edge, for its heat colours (mode 3): the blade's plane (origin xyz, w 12 if there's an edge; across;
		// along), then 12 points along the edge heel to tip in that plane (x, y each): the colours keep to it, however it
		// curves (a bearded axe's)
		float edge[36]{};
		// a mace's or warhammer's faces, for its heat colours (mode 3, edge[3] minus how many, up to 8): each where it is
		// (xyz) and how far behind it the colour reaches, then which way it faces and how far round it (negative: a
		// face, only what faces its way). Each face's heat is its band (cook[k])
		float faces[64]{};
		float fx2[4]{};                // a liquid's surface rippling, fat glinting on it
		float glass[4]{};              // fine glass (drawn last, far wall then near): rgb its tint, w on

		// Vertices (and indices) of our own, in desc's layout, sent this frame: a bow bent by its bones, a string, a tool
		// made in code. Kept in buffers of ours from frame to frame by dynKey (one per thing drawn this way).
		std::shared_ptr<const std::vector<std::uint8_t>>  dynVerts;
		std::shared_ptr<const std::vector<std::uint16_t>> dynIdx;
		std::uint64_t                                     dynKey = 0;
		// (set when the frame takes its references: whether vb/ib are the game's, held by the frame, or ours, filled
		// in when drawn and not the frame's to let go. Fixed then: dynVerts and dynIdx are emptied once sent.)
		bool heldVb = false, heldIb = false;
	};

	// The vertex layout of the meshes made in code: position (4 floats), uv (2 halves), normal and tangent (4 bytes
	// each; the bitangent's x in the position's w, its y and z in the normal's and tangent's w). 28 bytes.
	inline constexpr std::uint64_t kOwnDesc = 7ull | (0ull << 4) | (4ull << 8) | (5ull << 16) | (6ull << 20) |
	                                          ((1ull | 2ull | 8ull | 16ull | 0x400ull) << 44);
	inline constexpr std::uint32_t kOwnStride = 28;

	struct Sprite
	{
		enum class Kind
		{
			Flame = 0,  // additive, upright
			Smoke = 1,  // soft puff (steam, smoke)
			Ember = 2,  // a bright speck, additive
			Glow = 3,   // a soft radial glow, additive
			Bubble = 4, // a ring on the broth
			Grain = 5,  // a speck of salt or flour
			Streak = 6  // a spark's streak: rot turns it along its flight, stretch its length over its width; bright at its head
		};
		float pos[3]{};
		float size = 1.0f;       // half-width (world units)
		float stretch = 1.0f;    // height / width
		float color[4]{ 1, 1, 1, 1 };
		Kind  kind = Kind::Flame;
		float seed = 0.0f;
		float rot = 0.0f;
	};

	// A vertex of the enchanting effects (the preview's dynamic batch): where (world), u, v and a mode (what's drawn:
	// 0 the soft glow texture's alpha, 8 a mesh effect's swirls (their brightest channel), 1 a soft band across v, 2 a hard band, 3 the game's candle flame atlas, 4 its
	// candle glow, 6 a soft round end, 7 an energy stroke's round end, 5 an energy stroke with currents along u, 10 + L a
	// neon tube: u along it 0..L, v across it -1..1, its round ends past both), and a colour (linear rgb, strength)
	struct FxVert
	{
		float p[3]{};
		float u = 0, v = 0, m = 0;
		float c[4]{ 1, 1, 1, 1 };
	};

	struct Frame
	{
		std::vector<Item>   items;
		std::vector<Sprite> sprites;
		std::vector<std::array<float, 4>> occluders;  // what's on the board, as rough balls (middle, radius): soft
		                                              // shade on what's under and beside them
		float               viewProj[16]{};  // row-major: clip = M * (x, y, z, 1), in kitchen space (z up)
		float               camPos[3]{};
		float               camRight[3]{ 1, 0, 0 };
		float               camUp[3]{ 0, 0, 1 };
		float               reveal = 0.0f;  // the lab fading in (0..1)
		float               blur = 0.0f;    // the world behind blurred and darkened (0..1)
		float               keyDir[3]{ -0.32f, -0.45f, 0.83f };  // toward the key light
		float               shadowCenter[3]{ 0, 0, 0 };
		float               shadowHalf[2]{ 40, 24 };
		float               fire[4]{ 18, 3, 3, 40 };    // the fire's light: where, and its reach
		float               fireColor[3]{ 1.0f, 0.5f, 0.2f };  // linear, its brightness included
		float               fireHeat = 0.0f;  // how big the fire is (its flicker grows with it)
		float               haze[4]{};  // heat shimmer rising from here (world), and how strong (0: none)
		float               exposure = 1.1f;
		bool                show = false;
		// a place of its own around it (the smithy at night, as the preview's), not the game's world blurred behind:
		// its own backdrop colour and fog, and its own lights (in place of the warm key light and room fill)
		bool                own = false;
		float               backdrop[3]{ 0.024f, 0.031f, 0.043f };  // sRGB
		float               fog = 0.0f;                            // per game unit (exp2)
		float               fogColor[3]{ 0.0021f, 0.0025f, 0.0034f };  // linear
		float               keyColor[3]{ 1, 1, 1 };                // linear, its brightness included
		float               sky[3]{}, ground[3]{};
		float               lamp[4]{};       // a second light (a lantern): where, and its reach (0: none)
		float               lampColor[3]{};  // linear, its brightness included
		// the enchanting effects, drawn over everything lit (depth read, not written): the rune's strokes taking the
		// brightest of themselves and what's beneath (fxMax), then light added on top (fxAdd: sparks, the wisp, flames)
		std::vector<FxVert>        fxMax, fxAdd;
		float                      fxGain[2]{ 0.8f, 1.2f };
		ID3D11ShaderResourceView*  fxTex[4]{};  // the soft glow, the candle flame atlas, the candle glow, the orb's swirls (the game's)
		// the preview's look: bloom (the bright parts spilling light, this strong; 0 none), its filmic curve, a vignette
		// and a little film grain
		float                      bloom = 0.0f;
		bool                       previewTone = false;
	};

	void Prewarm();  // at load: compiles the shaders in the background, so the lab opens without a pause
	void        Submit(Frame&& a_frame);  // main thread, every frame the lab is open
	std::string Breadcrumb();             // what the lab was drawing (for a crash's log line), or empty
	void Clear();                  // closed: drop everything

	// The bounds of a mesh's vertices (in its own space), read back from the graphics card once: the food's meshes
	// don't say which way they're long, and the board needs to lay them along it. Ask on the main thread, collect later.
	// a_raw: the game's own copy of the vertices in memory, when it keeps one (read from it: nothing asked of the card)
	void RequestMeasure(std::uint64_t a_id, ID3D11Buffer* a_vb, std::uint64_t a_desc, std::uint32_t a_vertexCount, const std::uint8_t* a_raw = nullptr);
	bool MeasureResult(std::uint64_t a_id, float (&a_min)[3], float (&a_max)[3]);  // true once it's in
	bool MeasurePoints(std::uint64_t a_id, std::vector<float>& a_out);              // its vertices (x, y, z), once it's in
	// the colour a texture mostly is (its colourful texels counted most): asked for, then in a frame or two; alpha 1
	// when it had colour to go by
	void RequestAverage(ID3D11ShaderResourceView* a_tex);
	bool AverageResult(float (&a_out)[4]);
	void ForgetMeasures();  // the lab's meshes are let go: their buffers too

	// A mesh's positions and triangles, read back from the graphics card once (as RequestMeasure): for splitting a
	// mesh into its parts (the game's mortar and pestle are one). Positions are xyz in the shape's own space.
	void RequestGeometry(std::uint64_t a_id, ID3D11Buffer* a_vb, ID3D11Buffer* a_ib, std::uint64_t a_desc, std::uint32_t a_vertexCount, std::uint32_t a_indexCount,
		const std::uint8_t* a_rawV = nullptr, const std::uint16_t* a_rawI = nullptr);
	bool GeometryResult(std::uint64_t a_id, std::vector<float>& a_positions, std::vector<std::uint16_t>& a_indices);
	// An index buffer of our own (16-bit), for drawing part of a mesh; null if the graphics card isn't ready yet
	ID3D11Buffer* MakeIndexBuffer(const std::vector<std::uint16_t>& a_indices);
	// A mesh's vertex buffer as it is, byte for byte (asked with RequestGeometry): false until it's in
	bool GeometryRaw(std::uint64_t a_id, std::vector<std::uint8_t>& a_bytes);
	// A texture of our own from RGBA pixels (mipmapped, sRGB content as the game's are); null if the graphics card isn't
	// ready yet
	ID3D11ShaderResourceView* MakeTexture(int a_w, int a_h, const std::vector<std::uint8_t>& a_rgba);

	// Render thread (Present), before the interface draws.
	void Draw(IDXGISwapChain* a_swapChain, ID3D11Device* a_device, ID3D11DeviceContext* a_ctx);
	// Where Draw draws: the swap chain's buffer (null, the default), or the game's interface layer (Community Shaders
	// and the like composite the interface themselves): there the world behind isn't in the picture, so it's veiled
	void SetTarget(ID3D11Texture2D* a_target);
}
