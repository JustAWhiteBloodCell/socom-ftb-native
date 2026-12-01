#include "sim/ai_doors.h"

#include <algorithm>

#include "sim/rules.h"

namespace socom::sim {

std::vector<std::uint32_t> shutDoors(const Ground &ground, const Story &story, const State &state) {
	constexpr std::uint32_t kDoor = 0;
	std::vector<std::uint32_t> out;
	for (const formats::Usable &one : story.usables) {
		const bool door = one.how == kDoor && one.script != 0 && ground.has(one.node);
		if (door && (one.sides & (kFriend | kEnemy)) != 0 && value(state, one.variable) == 0) {
			out.push_back(one.node);
		}
	}
	return out;
}

void openDoors(const Story &story, State &state) {
	for (Person &person : state.people) {
		Mind &mind = person.mind;
		if (mind.opens == 0) {
			continue;
		}
		const float before = mind.opening;
		mind.opening -= rules::kStep;
		if (person.health <= 0 || mind.opening <= 0) {
			mind.opens = 0;
			mind.opening = 0;
			continue;
		}
		// When the door begins to turn, and once.
		constexpr float kBegins = rules::kTheirOpening - rules::kTheirOpeningBegins;
		const auto door = std::ranges::find(story.usables, mind.opens, &formats::Usable::node);
		if (before > kBegins && mind.opening <= kBegins && door != story.usables.end() && value(state, door->variable) == 0) {
			use(story, state, static_cast<std::size_t>(door - story.usables.begin()));
		}
	}
}

}  // namespace socom::sim
