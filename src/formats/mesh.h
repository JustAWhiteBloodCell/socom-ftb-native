#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "formats/parts.h"

namespace socom::formats {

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
	bool secondGroup = false;
	bool translucent = false;  // by its own flag or color; see also its texture
	std::array<float, 3> middle{};  // of its box, before any placement
	std::array<float, 2> uvScale{1, 1};
	std::array<float, 2> uvOffset{};
	std::array<float, 2> scroll{};  // how fast it moves, in textures a second; set by applyScrolls
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};  // RGBA, for vertices without one
};

// docs/re/meshes.md, Fireteam Bravo 2 layout only.
struct Mesh {
	std::uint32_t hash = 0;
	std::array<std::array<float, 3>, 8> box{};
	std::size_t firstGroup = 0;   // state blocks, and so lists, in the first group
	std::vector<DrawList> lists;  // first group, then second
	std::vector<Material> materials;  // one per list
};

// Sets the scroll of the materials that records of a part are for.
void applyScrolls(Mesh &mesh, std::span<const Scroll> scrolls);

// Parses one object of the first table. Vertices of every list are inside the object.
[[nodiscard]] std::expected<Mesh, Error> parseMesh(std::span<const std::byte> object);
// The same of the layout with state blocks of 0x180, which hold their own draws (docs/re/ftb1.md). One list a block, all in the first group.
[[nodiscard]] std::expected<Mesh, Error> parseMesh180(std::span<const std::byte> object);

// What every layout of meshes gives; a game's profile picks the layout (docs/design/games.md). Keeps nothing.
class MeshReader {
public:
	virtual ~MeshReader() = default;
	// One object of the first table. Bytes that are not of this layout are an error that names it.
	[[nodiscard]] virtual std::expected<Mesh, Error> read(std::span<const std::byte> object) const = 0;
	// Such as "mesh-140", for messages and cache keys.
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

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
