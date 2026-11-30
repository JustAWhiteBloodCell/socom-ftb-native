#pragma once

#include <array>
#include <cmath>

#include "render/types.h"

namespace socom::render {

// A box along the axes. As it is made there is nothing in it.
struct Box {
	std::array<float, 3> low{INFINITY, INFINITY, INFINITY}, high{-INFINITY, -INFINITY, -INFINITY};

	void add(const std::array<float, 3> &point) {
		for (std::size_t k = 0; k < 3; ++k) {
			low[k] = std::fmin(low[k], point[k]);
			high[k] = std::fmax(high[k], point[k]);
		}
	}
};

// What a transform shows.
class Frustum {
public:
	explicit Frustum(const Matrix &m) {
		const auto row = [&](std::size_t r) { return std::array{m[r], m[4 + r], m[8 + r], m[12 + r]}; };
		const auto x = row(0), y = row(1), z = row(2), w = row(3);
		for (std::size_t k = 0; k < 4; ++k) {
			planes_[0][k] = w[k] + x[k];
			planes_[1][k] = w[k] - x[k];
			planes_[2][k] = w[k] + y[k];
			planes_[3][k] = w[k] - y[k];
			planes_[4][k] = z[k];
			planes_[5][k] = w[k] - z[k];
		}
	}

	// False only for what would be clipped away as a whole, with room for what rounding does.
	[[nodiscard]] bool sees(const Box &box) const {
		for (const std::array<float, 4> &plane : planes_) {
			float most = plane[3], size = std::abs(plane[3]);
			for (std::size_t k = 0; k < 3; ++k) {
				const float a = plane[k] * box.low[k], b = plane[k] * box.high[k];
				most += a > b ? a : b;
				size += std::abs(a) > std::abs(b) ? std::abs(a) : std::abs(b);
			}
			if (most < -kRoom * size) {
				return false;
			}
		}
		return true;
	}

private:
	static constexpr float kRoom = 1e-3f;
	std::array<std::array<float, 4>, 6> planes_{};
};

}  // namespace socom::render
