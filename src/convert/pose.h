#pragma once

#include <array>
#include <span>
#include <vector>

#include "formats/animation.h"
#include "formats/node.h"
#include "formats/skeleton.h"

namespace socom::convert {

using Matrix = formats::node::Matrix;

// For each bone, what takes a vertex from the pose it is stored in to the posed skeleton. Without a clip that is no
// change. A clip repeats; its last frame leads back to the first. Where the root of the skeleton travels to is left out.
[[nodiscard]] std::vector<Matrix> pose(const formats::Skeleton &skeleton, const formats::Clip *clip, float seconds);

// A clip and how much of it is in a mix. The clip is the caller's.
struct Share {
	const formats::Clip *clip = nullptr;
	float weight = 0;
};

// What a blend plays at a speed: one clip, or two neighbours by where the speed is between the second's lowest and the first's highest.
// Below or above all of them, the first or the last.
[[nodiscard]] std::vector<Share> mix(const formats::Animations &animations, const formats::Blend &blend, float speed);

// How many turns of its clips a mix goes through in a second, all at the same place: so that feet do not slide, as far as
// the clips tell how far they go. A clip that stays in place goes through in its own length.
[[nodiscard]] float turnsPerSecond(std::span<const Share> shares, float speed);

// How the nodes of a skeleton are turned from their parents, and where the first bone is.
struct LocalPose {
	struct Node {
		bool moved = false;  // else it is at rest
		std::array<float, 4> turn{};
		std::array<float, 3> position{};
	};
	std::vector<Node> nodes;  // none: all at rest
	Node weapon;              // relative to the hand that holds it
};

// A mix of clips at one place in their turn.
[[nodiscard]] LocalPose localPose(const formats::Skeleton &skeleton, std::span<const Share> shares, float turns);

// Between two poses of one skeleton: share 0 is the first. A node that only one of them moves is as in the second.
[[nodiscard]] LocalPose fade(const LocalPose &from, const LocalPose &to, float share);

// What a second pose moves in place of that of the first, by a share. docs/re/animations.md
[[nodiscard]] LocalPose over(const LocalPose &first, const LocalPose &second, float share);

[[nodiscard]] std::vector<Matrix> matrices(const formats::Skeleton &skeleton, const LocalPose &pose);

// Where the nodes of a skeleton are, in the space of the first one's parent.
[[nodiscard]] std::vector<Matrix> places(const formats::Skeleton &skeleton, const LocalPose &pose);
[[nodiscard]] Matrix placeOf(const LocalPose::Node &node);

// As above, with the clips of a mix at the same place in their turn.
[[nodiscard]] std::vector<Matrix> pose(const formats::Skeleton &skeleton, std::span<const Share> shares, float turns);

}  // namespace socom::convert
