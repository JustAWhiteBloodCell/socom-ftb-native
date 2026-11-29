#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// The PSP's vertex format, decoded from the 24-bit argument of its command.
struct VertexFormat {
	std::uint32_t bits = 0;
	std::size_t stride = 0;
	std::size_t uv = 0;        // offsets of what each vertex has; see the fields of bits for which
	std::size_t color = 0;
	std::size_t normal = 0;
	std::size_t position = 0;  // three floats
	unsigned weights = 0;      // number of bone weights, 0 if none
};

struct Draw {
	std::uint8_t primitive = 0;  // the PSP's number for it, 0 to 6
	std::uint16_t count = 0;
};

struct DrawList {
	VertexFormat format;
	std::size_t vertices = 0;  // offset of the first vertex, from the start of the object
	std::size_t count = 0;     // the sum of the draws' counts
	std::vector<Draw> draws;
	std::vector<std::uint8_t> bones;  // one per weight: which bone it is for
};

// What a list is drawn with, from its state block.
struct Material {
	std::uint32_t texture = 0;  // hash of a texture record, 0 for none
	bool culled = false;        // hide triangles that are clockwise seen from the viewer
	bool writesDepth = true;
	bool fogged = true;
	std::array<float, 2> uvScale{1, 1};
	std::array<float, 2> uvOffset{};  // where the game starts; it moves some
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};  // RGBA, for vertices without one
};

// docs/re/meshes.md, Fireteam Bravo 2 layout only.
struct Mesh {
	std::array<std::array<float, 3>, 8> box{};
	std::size_t firstGroup = 0;   // state blocks, and so lists, in the first group
	std::vector<DrawList> lists;  // first group, then second
	std::vector<Material> materials;  // one per list
};

// Parses one object of the first table. Vertices of every list are inside the object.
[[nodiscard]] std::expected<Mesh, Error> parseMesh(std::span<const std::byte> object);

// index must be below list.count, and object the one the list was parsed from.
[[nodiscard]] std::array<float, 3> position(std::span<const std::byte> object, const DrawList &list, std::size_t index);

struct MeshVertex {
	std::array<float, 8> weights{};  // as many as the format has
	std::array<float, 3> position{};
	std::array<float, 2> uv{};  // before the material's scale and offset
	std::optional<std::array<std::uint8_t, 4>> color;  // RGBA
	std::optional<std::array<float, 3>> normal;        // not of length 1
};
[[nodiscard]] MeshVertex vertex(std::span<const std::byte> object, const DrawList &list, std::size_t index);

}  // namespace socom::formats
