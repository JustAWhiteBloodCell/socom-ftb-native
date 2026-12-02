#pragma once

#include "campaign.h"
#include "sim/simulation.h"
#include "sim/story.h"

namespace socom::apps {

// What the page of results shows of a mission as it is now, docs/re/ui-missions.md: the tally's counters and grades, and the objectives done.
[[nodiscard]] Statistics statistics(const sim::Story &story, const sim::State &state);

}  // namespace socom::apps
