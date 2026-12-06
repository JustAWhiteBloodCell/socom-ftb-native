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

namespace {

// What a mix does with the node that has a name.
LocalPose::Node mixed(std::span<const Share> shares, std::uint32_t name, float place) {
	LocalPose::Node node;
	float weight = 0;
	for (const Share &share : shares) {
		const auto track = std::ranges::find(share.clip->tracks, name, &formats::Track::bone);
		if (track == share.clip->tracks.end()) {
			continue;
		}
		const float frame = place * static_cast<float>(share.clip->frames);
		const auto q = unit(at(track->rotations, frame));
		const float dot = q[0] * node.turn[0] + q[1] * node.turn[1] + q[2] * node.turn[2] + q[3] * node.turn[3];
		for (std::size_t k = 0; k < 4; ++k) {
			node.turn[k] += (dot < 0 ? -q[k] : q[k]) * share.weight;
		}
		const auto p = at(track->positions, frame);
		for (std::size_t k = 0; k < 3; ++k) {
			node.position[k] += p[k] * share.weight;
		}
		weight += share.weight;
	}
	if (weight > 0) {
		node.moved = true;
		node.turn = unit(node.turn);
		for (float &value : node.position) {
			value /= weight;
		}
	}
	return node;
}

LocalPose::Node faded(const LocalPose::Node &a, const LocalPose::Node &b, float share) {
	if (!a.moved || !b.moved) {
		return b;  // Nothing to fade between.
	}
	LocalPose::Node out = b;
	const float dot = a.turn[0] * b.turn[0] + a.turn[1] * b.turn[1] + a.turn[2] * b.turn[2] + a.turn[3] * b.turn[3];
	for (std::size_t k = 0; k < 4; ++k) {
		out.turn[k] = a.turn[k] * (1 - share) + (dot < 0 ? -b.turn[k] : b.turn[k]) * share;
	}
	out.turn = unit(out.turn);
	for (std::size_t k = 0; k < 3; ++k) {
		out.position[k] = a.position[k] * (1 - share) + b.position[k] * share;
	}
	return out;
}

// The names that tracks and nodes have, as the CRC-32 of "weapon".
constexpr std::uint32_t kWeapon = 0x6933A7E6;

struct Posed {
	std::vector<Matrix> rest, posed;
};
Posed poseNodes(const formats::Skeleton &skeleton, const LocalPose &pose) {
	const std::size_t count = skeleton.nodes.size();
	Posed out{std::vector<Matrix>(count), std::vector<Matrix>(count)};
	for (std::size_t i = 0; i < count; ++i) {
		const formats::SkeletonNode &node = skeleton.nodes[i];
		Matrix local = node.rest;
		if (i < pose.nodes.size() && pose.nodes[i].moved) {
			local = rotation(pose.nodes[i].turn);
			// Only the first bone takes its position from the clip. The root stays, and the rest are rigid.
			for (std::size_t k = 0; k < 3; ++k) {
				local[12 + k] = i == 1 ? 0 : i == kFirstBone ? pose.nodes[i].position[k] : node.rest[12 + k];
			}
		}
		out.rest[i] = i == 0 ? node.rest : formats::node::multiply(node.rest, out.rest[node.parent]);
		out.posed[i] = i == 0 ? local : formats::node::multiply(local, out.posed[node.parent]);
	}
	return out;
}

}  // namespace

LocalPose localPose(const formats::Skeleton &skeleton, std::span<const Share> shares, float turns) {
	const float place = turns - std::floor(turns);
	LocalPose out;
	for (std::size_t i = 0; i < skeleton.nodes.size(); ++i) {
		out.nodes.push_back(i > 0 ? mixed(shares, skeleton.nodes[i].hash, place) : LocalPose::Node{});
	}
	out.weapon = mixed(shares, kWeapon, place);
	return out;
}

LocalPose fade(const LocalPose &from, const LocalPose &to, float share) {
	LocalPose out = to;
	for (std::size_t i = 0; i < std::min(from.nodes.size(), to.nodes.size()); ++i) {
		out.nodes[i] = faded(from.nodes[i], to.nodes[i], share);
	}
	// A clip without a place for the weapon leaves it where it was.
	out.weapon = to.weapon.moved ? faded(from.weapon, to.weapon, share) : from.weapon;
	return out;
}

LocalPose over(const LocalPose &first, const LocalPose &second, float share) {
	LocalPose out = first;
	for (std::size_t i = 0; i < std::min(first.nodes.size(), second.nodes.size()); ++i) {
		if (second.nodes[i].moved) {
			out.nodes[i] = faded(first.nodes[i], second.nodes[i], share);
		}
	}
	if (second.weapon.moved) {
		out.weapon = faded(first.weapon, second.weapon, share);
	}
	return out;
}

std::vector<Matrix> matrices(const formats::Skeleton &skeleton, const LocalPose &pose) {
	const Posed nodes = poseNodes(skeleton, pose);
	std::vector<Matrix> out;
	// By the bones' numbers, as a mesh's bone bytes name them. A number that no node has stays at rest.
	for (std::size_t i = 0; i < skeleton.nodes.size(); ++i) {
		if (const auto bone = skeleton.nodes[i].bone) {
			out.resize(std::max<std::size_t>(out.size(), *bone + 1u), formats::node::kIdentity);
			out[*bone] = pose.nodes.empty() ? formats::node::kIdentity : formats::node::multiply(inverse(nodes.rest[i]), nodes.posed[i]);
		}
	}
	return out;
}

std::vector<Matrix> places(const formats::Skeleton &skeleton, const LocalPose &pose) { return poseNodes(skeleton, pose).posed; }

Matrix placeOf(const LocalPose::Node &node) {
	Matrix out = node.moved ? rotation(node.turn) : formats::node::kIdentity;
	std::ranges::copy(node.position, out.begin() + 12);
	return out;
}

std::vector<Matrix> pose(const formats::Skeleton &skeleton, std::span<const Share> shares, float turns) {
	return matrices(skeleton, shares.empty() ? LocalPose{} : localPose(skeleton, shares, turns));
}

std::vector<Matrix> pose(const formats::Skeleton &skeleton, const formats::Clip *clip, float seconds) {
	const Share all{clip, 1};
	return clip == nullptr ? pose(skeleton, std::span<const Share>{}, 0) : pose(skeleton, std::span(&all, 1), seconds / clip->seconds);
}

}  // namespace socom::convert
