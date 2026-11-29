#pragma once

#include <span>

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

// As above, with the clips of a mix at the same place in their turn.
[[nodiscard]] std::vector<Matrix> pose(const formats::Skeleton &skeleton, std::span<const Share> shares, float turns);

}  // namespace socom::convert
