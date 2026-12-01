#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "convert/pose.h"
#include "formats/level.h"
#include "formats/mesh.h"
#include "formats/universe.h"

namespace socom::convert {

// Triangles ready to draw. Not cached: making them is no slower than reading them would be.
struct Model {
	struct Vertex {
		std::array<float, 3> position{};
		std::array<std::uint8_t, 4> color{};  // RGBA
		std::array<float, 2> uv{};
	};
	struct Batch {
		std::uint32_t first = 0;  // in indices
		std::uint32_t count = 0;
		formats::Material material;
		bool cut = false;     // as of a placement
		bool listed = false;  // of a mesh that a level lists, as opposed to places
		std::uint32_t below = 0;  // as of a placement
	};
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	std::vector<Batch> batches;
	std::size_t otherPrimitives = 0;  // draws of points, lines and sprites, which are left out
};

// A vertex of a model as append makes it, before it is moved and lit.
struct Unposed {
	std::array<float, 3> position{};
	std::array<std::uint8_t, 4> color{};  // if it is not lit
	std::array<float, 2> uv{};
	std::array<float, 3> normal{};
	bool lit = false;
	std::array<float, 8> weights{};
	std::array<std::uint16_t, 8> bones{};  // in a palette, whose first matrix changes nothing
};

// The color of a material that is lit, which is what append lights vertices with.
inline constexpr std::array<std::uint8_t, 4> kLitMaterial{255, 255, 255, 255};

// Adds every list of a mesh. Weighted vertices are moved by the bones, or stay as
// they are stored if there are none. With a universe, weighted lists
// and those without vertex colors get its light, at full brightness. All others, and everything without one, get
// their vertex colors or else the material's. With a place, what is not weighted is moved there first.
void append(Model &model, std::span<const std::byte> object, const formats::Mesh &mesh, const formats::Universe *universe = nullptr,
			std::span<const Matrix> bones = {}, const Matrix *place = nullptr);

// The same vertices as append makes, unposed. bones: from where in the palette the mesh's bones are, if it is moved by any; place: what moves
// vertices without weights.
void appendUnposed(std::vector<Unposed> &vertices, std::span<const std::byte> object, const formats::Mesh &mesh, bool lit, std::optional<std::uint16_t> bones, std::uint16_t place);

// The same, moved by a placement and with its color.
void append(Model &model, std::span<const std::byte> object, const formats::Mesh &mesh, const formats::Placement &placement);

}  // namespace socom::convert
