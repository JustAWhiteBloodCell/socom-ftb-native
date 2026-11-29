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

// Of length 1, or no turn if it has none.
std::array<float, 4> unit(const std::array<float, 4> &q) {
	const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
	if (!std::isnormal(length)) {
		return {0, 0, 0, 1};
	}
	return {q[0] / length, q[1] / length, q[2] / length, q[3] / length};
}

Matrix rotation(const std::array<float, 4> &q) {
	const auto [x, y, z, w] = unit(q);
	return {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
			2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
			2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
			0, 0, 0, 1};
}

}  // namespace

std::vector<Share> mix(const formats::Animations &animations, const formats::Blend &blend, float speed) {
	for (std::size_t i = 0; i < blend.parts.size(); ++i) {
		const formats::Blend::Part &part = blend.parts[i];
		const formats::Clip *clip = &animations.clips[part.clip];
		if (i + 1 == blend.parts.size() || speed < blend.parts[i + 1].lowest) {
			return {{clip, 1}};
		}
		const formats::Blend::Part &next = blend.parts[i + 1];
		if (speed < part.highest) {
			const float share = (speed - next.lowest) / (part.highest - next.lowest);
			return {{clip, 1 - share}, {&animations.clips[next.clip], share}};
		}
	}
	return {};
}

float turnsPerSecond(std::span<const Share> shares, float speed) {
	float turns = 0;
	for (const Share &share : shares) {
		turns += share.weight * (share.clip->distance > 0 ? speed / share.clip->distance : 1 / share.clip->seconds);
	}
	return turns;
}

std::vector<Matrix> pose(const formats::Skeleton &skeleton, std::span<const Share> shares, float turns) {
	const std::size_t count = skeleton.nodes.size();
	const float place = turns - std::floor(turns);
	std::vector<Matrix> rest(count), posed(count), out;
	for (std::size_t i = 0; i < count; ++i) {
		const formats::SkeletonNode &node = skeleton.nodes[i];
		Matrix local = node.rest;
		std::array<float, 4> turn{};
		std::array<float, 3> moved{};
		float weight = 0;
		for (const Share &share : i > 0 ? shares : std::span<const Share>{}) {
			const auto track = std::ranges::find(share.clip->tracks, node.hash, &formats::Track::bone);
			if (track == share.clip->tracks.end()) {
				continue;
			}
			const float frame = place * static_cast<float>(share.clip->frames);
			const auto q = unit(at(track->rotations, frame));
			const float dot = q[0] * turn[0] + q[1] * turn[1] + q[2] * turn[2] + q[3] * turn[3];
			for (std::size_t k = 0; k < 4; ++k) {
				turn[k] += (dot < 0 ? -q[k] : q[k]) * share.weight;
			}
			const auto p = at(track->positions, frame);
			for (std::size_t k = 0; k < 3; ++k) {
				moved[k] += p[k] * share.weight;
			}
			weight += share.weight;
		}
		if (weight > 0) {
			local = rotation(turn);
			// Only the first bone takes its position from the clip. The root stays, and the rest are rigid.
			for (std::size_t k = 0; k < 3; ++k) {
				local[12 + k] = i == 1 ? 0 : i == kFirstBone ? moved[k] / weight : node.rest[12 + k];
			}
		}
		rest[i] = i == 0 ? node.rest : formats::node::multiply(node.rest, rest[node.parent]);
		posed[i] = i == 0 ? local : formats::node::multiply(local, posed[node.parent]);
		if (i >= kFirstBone) {
			out.push_back(shares.empty() ? formats::node::kIdentity : formats::node::multiply(inverse(rest[i]), posed[i]));
		}
	}
	return out;
}

std::vector<Matrix> pose(const formats::Skeleton &skeleton, const formats::Clip *clip, float seconds) {
	const Share all{clip, 1};
	return clip == nullptr ? pose(skeleton, std::span<const Share>{}, 0) : pose(skeleton, std::span(&all, 1), seconds / clip->seconds);
}

}  // namespace socom::convert
