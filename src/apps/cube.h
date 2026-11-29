// The test scene of socom_view and socom_shots: an original cube and pattern.
#pragma once

#include <cmath>
#include <utility>
#include <vector>

#include "render/types.h"

namespace socom::cube {

struct Cube {
	std::vector<render::Vertex> vertices;
	std::vector<std::uint32_t> indices;
};

inline Cube makeCube() {
	Cube cube;
	for (std::uint32_t axis = 0; axis < 3; ++axis) {
		for (const float side : {-1.0f, 1.0f}) {
			const auto base = static_cast<std::uint32_t>(cube.vertices.size());
			for (const auto &[u, v] : {std::pair{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}) {
				render::Vertex vertex{{}, {40, 40, 40, 255}};
				vertex.position[axis] = side;
				vertex.position[(axis + 1) % 3] = u;
				vertex.position[(axis + 2) % 3] = v;
				vertex.color[axis] = side > 0 ? 230 : 130;
				vertex.uv = {u + 1, v + 1};
				cube.vertices.push_back(vertex);
			}
			for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
				cube.indices.push_back(base + i);
			}
		}
	}
	return cube;
}

// Perspective times a move back times a turn around y and x.
inline render::Matrix makeTransform(float angle) {
	const float c = std::cos(angle), s = std::sin(angle), k = std::cos(0.5f), t = std::sin(0.5f);
	const float near = 0.1f, far = 20.0f, focal = 1.6f, distance = 5.0f;
	const float aspect = static_cast<float>(render::kPspScreen.width) / static_cast<float>(render::kPspScreen.height);
	const float turn[3][3] = {{c, 0, s}, {t * s, k, -t * c}, {-k * s, t, k * c}};
	render::Matrix m{};
	for (std::size_t column = 0; column < 3; ++column) {
		m[4 * column + 0] = focal / aspect * turn[0][column];
		m[4 * column + 1] = -focal * turn[1][column];
		m[4 * column + 2] = far / (far - near) * turn[2][column];
		m[4 * column + 3] = turn[2][column];
	}
	m[14] = far / (far - near) * (distance - near);
	m[15] = distance;
	return m;
}

// An original pattern: a checkerboard of two grays.
inline render::Picture makePattern() {
	render::Picture picture{{16, 16}, {}};
	for (std::uint32_t i = 0; i < 256; ++i) {
		const std::uint8_t level = (i / 16 / 4 + i % 16 / 4) % 2 == 0 ? 255 : 150;
		picture.rgba.insert(picture.rgba.end(), {level, level, level, 255});
	}
	return picture;
}

}  // namespace socom::cube
