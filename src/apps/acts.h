#pragma once

#include <map>
#include <set>

#include "assets/library.h"
#include "sim/story.h"

namespace socom::apps {

// The clips of actions, by the hashes of their names; those that no kind of people has are left out.
[[nodiscard]] std::map<std::uint32_t, sim::Story::Act> acts(assets::Library &library, const std::set<std::uint32_t> &actions);

}  // namespace socom::apps
