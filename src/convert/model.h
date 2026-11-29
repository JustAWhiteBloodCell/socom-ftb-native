#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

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
	};
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	std::vector<Batch> batches;
	std::size_t otherPrimitives = 0;  // draws of points, lines and sprites, which are left out
};

// Adds every list of a mesh. Skinned meshes get the pose they are stored in. With a universe, weighted lists
// and those without vertex colors get its light, at full brightness. All others, and everything without one, get
// their vertex colors or else the material's.
void append(Model &model, std::span<const std::byte> object, const formats::Mesh &mesh, const formats::Universe *universe = nullptr);

// The same, moved by a placement and with its color.
void append(Model &model, std::span<const std::byte> object, const formats::Mesh &mesh, const formats::Placement &placement);

}  // namespace socom::convert
