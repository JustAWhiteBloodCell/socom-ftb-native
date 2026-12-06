#pragma once

#include <vector>

#include "formats/animation.h"
#include "sim/clips.h"

namespace socom::apps {

// The disc's number of each clip the engine plays, found by the hash of its name in the disc's BONE entries, in the
// order the library reads them. A clip that is only part of a blend does not count; the blend does.
struct ClipsFound {
	sim::ClipNumbers numbers;
	std::vector<sim::Clip> missing;  // that the disc has none of; their numbers are 0, which the engine takes as none
};
[[nodiscard]] ClipsFound clipNumbers(const formats::Animations &animations);

}  // namespace socom::apps
