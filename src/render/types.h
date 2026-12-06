#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace socom::render {

struct Error {
	std::string message;
};

struct Extent {
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	bool operator==(const Extent &) const = default;
};

inline constexpr Extent kPspScreen{480, 272};

// Accurate and Enhanced are only settings: one renderer draws both.
struct Settings {
	std::uint32_t scale = 1;    // of the PSP's resolution
	std::uint32_t samples = 1;  // multisample antialiasing: 1, 2, 4 or 8, lowered to what the device has
	bool smoothUpscale = false;
	bool fineDepth = false;  // 32-bit depth instead of the PSP's 16
	bool sixteenBit = true;  // the PSP's colors of 5, 6 and 5 bits, dithered as it does, docs/re/ui-drawing.md

	static Settings accurate() { return {}; }
	static Settings enhanced() { return {.scale = 3, .samples = 4, .smoothUpscale = true, .fineDepth = true, .sixteenBit = false}; }
	bool operator==(const Settings &) const = default;
};

struct Vertex {
	std::array<float, 3> position;
	std::array<std::uint8_t, 4> color;  // RGBA, multiplied with the texture
	std::array<float, 2> uv{};
};

// A vertex that the card moves by matrices of the scene's rows, as a body says, and lights.
struct BodyVertex {
	std::array<float, 3> position;
	std::array<std::uint8_t, 4> color;  // RGBA, of one that is not lit
	std::array<float, 2> uv{};
	std::array<float, 3> normal{};
	float lit = 0;  // or 1
	std::array<float, 8> weights{};  // need not add up to 1
	std::array<std::uint16_t, 8> bones{};
};

// Four numbers of what the card gets for bodies. Those of one are, in this order: where it is, in x, y and z, which is added after its
// matrices; the ambient light; for each of two lights the way to it, not of length 1, and its color; and for each matrix three rows, which
// times x, y, z and 1 are what x, y and z become. Light is in the PSP's numbers, as convert::LightTerms has them.
using Row = std::array<float, 4>;
inline constexpr std::size_t kBodyRows = 6, kMatrixRows = 3;

// Column-major, to Vulkan clip space (y down, depth 0 to 1).
using Matrix = std::array<float, 16>;

class Geometry;
class Phases;
class Texture;

enum class Filter { Nearest, Linear };

struct Sampling {
	Filter filter = Filter::Nearest;
	bool clampU = false;  // else repeat
	bool clampV = false;
};

// How a color is combined with what is already drawn. Alpha scales the color in Mix, Add and Subtract.
enum class Blend { None, Mix, Add, Subtract, AddPlain };

// Pixels that are skipped, by their alpha: with none of it, or with no more than 196 of 255.
enum class Discard { Nothing, Clear, Faint };
inline constexpr std::array<float, 3> kLeastAlpha{0, 0.5f / 255, 196.5f / 255};  // that is drawn. Pictures have 8 bits of it.

struct Material {
	const Texture *texture = nullptr;  // none: plain vertex colors. Made by the renderer that draws the scene.
	Blend blend = Blend::None;
	bool hideClockwise = false;  // as they appear on the screen
	bool writeDepth = true;
	bool fogged = false;        // by the scene's fog
	std::array<float, 2> uvShift{};  // added to the texture coordinates
	Discard discard = Discard::Nothing;
	bool flat = false;  // positions are clip coordinates already: the scene's transform is not used
	bool operator==(const Material &) const = default;
};

// Indices first to first + count are drawn with the material.
struct Batch {
	std::uint32_t first = 0;
	std::uint32_t count = 0;
	Material material;
	const Geometry *geometry = nullptr;  // none: the scene's own triangles. Made by the renderer that draws the scene.
	std::uint32_t body = 0;  // of a geometry of bodies: the first of its rows
};

struct Fog {
	std::array<float, 3> color{};
	float start = 0;  // distances along the view: what the transform puts into w
	float end = 0;    // no more than start: none
};

// Its own triangles are sent to the device for each picture.
struct Scene {
	std::span<const Vertex> vertices;
	std::span<const std::uint32_t> indices;  // triangles
	Matrix transform{};
	std::array<float, 4> clear{0, 0, 0, 1};
	std::span<const Batch> batches;  // drawn in order
	Fog fog{};
	std::span<const Row> rows{};  // of the bodies
	Phases *phases = nullptr;  // who measures
};

struct Picture {
	Extent extent;
	std::vector<std::uint8_t> rgba;
};

}  // namespace socom::render
