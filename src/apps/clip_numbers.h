#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "formats/animation.h"
#include "formats/animset.h"
#include "sim/clips.h"

namespace socom::apps {

// The disc's number of each clip the engine plays, found by the hash of its name in the disc's BONE entries, in the
// order the library reads them. A clip that is only part of a blend does not count; the blend does.
struct ClipsFound {
	sim::ClipNumbers numbers;
	std::vector<sim::Clip> missing;  // that the disc has none of; their numbers are 0, which the engine takes as none
};
[[nodiscard]] ClipsFound clipNumbers(const formats::Animations &animations);

// What a kind of character (its name, docs/re/animsets.md) plays in place of the named clips: the names are the clips of
// one kind, the one whose actions play most of them, and for each clip the first action that kind plays it for says what
// this kind plays instead. Civilians stand, walk and lie down so without a weapon. Where the kind has no such action, or
// the disc no such kind, the named clip. still: the action (its hash) that the kind plays standing still, where a game's
// is not the one of the named clips (sim::Rules::stills); one that the kind already plays so, or has none of, changes nothing.
[[nodiscard]] sim::ClipNumbers ofKind(const sim::ClipNumbers &named, const formats::AnimationSet &set, std::uint32_t kind,
									  std::optional<std::uint32_t> still = std::nullopt);

}  // namespace socom::apps
