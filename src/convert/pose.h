#pragma once

#include "formats/animation.h"
#include "formats/node.h"
#include "formats/skeleton.h"

namespace socom::convert {

using Matrix = formats::node::Matrix;

// For each bone, what takes a vertex from the pose it is stored in to the posed skeleton. Without a clip that is no
// change. A clip repeats; its last frame leads back to the first. Where the root of the skeleton travels to is left out.
[[nodiscard]] std::vector<Matrix> pose(const formats::Skeleton &skeleton, const formats::Clip *clip, float seconds);

}  // namespace socom::convert
