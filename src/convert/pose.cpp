#include "convert/pose.h"

#include <algorithm>
#include <cmath>

namespace socom::convert {

namespace {

constexpr std::size_t kFirstBone = 2;

// The inverse of a matrix whose last column is 0 0 0 1, or no change if it has none.
Matrix inverse(const Matrix &m) {
	const auto cofactor = [&m](std::size_t row, std::size_t column) {
		const std::size_t a = (row + 1) % 3, b = (row + 2) % 3, c = (column + 1) % 3, d = (column + 2) % 3;
		return m[4 * a + c] * m[4 * b + d] - m[4 * a + d] * m[4 * b + c];
	};
	const float determinant = m[0] * cofactor(0, 0) + m[1] * cofactor(0, 1) + m[2] * cofactor(0, 2);
	if (!std::isnormal(determinant)) {
		return formats::node::kIdentity;
	}
	Matrix out = formats::node::kIdentity;
	for (std::size_t row = 0; row < 3; ++row) {
		for (std::size_t column = 0; column < 3; ++column) {
			out[4 * row + column] = cofactor(column, row) / determinant;
		}
	}
	for (std::size_t column = 0; column < 3; ++column) {
		out[12 + column] = -(m[12] * out[column] + m[13] * out[4 + column] + m[14] * out[8 + column]);
	}
	return out;
}

// The value at a time in frames. The last frame leads to the first. Rotations are made to have length 1 again.
template <std::size_t N>
std::array<float, N> at(const std::vector<std::array<float, N>> &keys, float frame) {
	if (keys.size() == 1) {
		return keys.front();
	}
	const auto i = static_cast<std::size_t>(frame) % keys.size();
	const float t = frame - std::floor(frame);
	std::array<float, N> out = keys[i];
	const std::array<float, N> &next = keys[(i + 1) % keys.size()];
	float dot = 0;
	for (std::size_t k = 0; k < N; ++k) {
		dot += out[k] * next[k];
	}
	// A rotation and its negative are the same: go the short way.
	const float sign = N == 4 && dot < 0 ? -1.0f : 1.0f;
	for (std::size_t k = 0; k < N; ++k) {
		out[k] = out[k] * (1 - t) + sign * next[k] * t;
	}
	return out;
}

Matrix rotation(std::array<float, 4> q) {
	const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
	if (!std::isnormal(length)) {
		return formats::node::kIdentity;
	}
	const float x = q[0] / length, y = q[1] / length, z = q[2] / length, w = q[3] / length;
	return {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
			2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
			2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
			0, 0, 0, 1};
}

}  // namespace

std::vector<Matrix> pose(const formats::Skeleton &skeleton, const formats::Clip *clip, float seconds) {
	const std::size_t count = skeleton.nodes.size();
	std::vector<Matrix> rest(count), posed(count), out;
	float frame = 0;
	if (clip != nullptr) {
		const float turns = seconds / clip->seconds;
		frame = (turns - std::floor(turns)) * static_cast<float>(clip->frames);
	}
	for (std::size_t i = 0; i < count; ++i) {
		const formats::SkeletonNode &node = skeleton.nodes[i];
		Matrix local = node.rest;
		if (clip != nullptr && i > 0) {
			const auto track = std::ranges::find(clip->tracks, node.hash, &formats::Track::bone);
			if (track != clip->tracks.end()) {
				local = rotation(at(track->rotations, frame));
				// Only the first bone takes its position from the clip. The root stays, and the rest are rigid.
				const std::array<float, 3> own{node.rest[12], node.rest[13], node.rest[14]};
				const auto position = i == 1 ? std::array<float, 3>{} : i == kFirstBone ? at(track->positions, frame) : own;
				std::ranges::copy(position, local.begin() + 12);
			}
		}
		rest[i] = i == 0 ? node.rest : formats::node::multiply(node.rest, rest[node.parent]);
		posed[i] = i == 0 ? local : formats::node::multiply(local, posed[node.parent]);
		if (i >= kFirstBone) {
			out.push_back(clip == nullptr ? formats::node::kIdentity : formats::node::multiply(inverse(rest[i]), posed[i]));
		}
	}
	return out;
}

}  // namespace socom::convert
