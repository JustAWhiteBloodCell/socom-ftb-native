#include "sim/tally.h"

#include <algorithm>
#include <cstdint>


namespace socom::sim {

namespace {

void add(std::uint16_t &counter) { counter = static_cast<std::uint16_t>(std::min<int>(counter + 1, UINT16_MAX)); }

}  // namespace

std::vector<bool> alive(const State &state) {
	std::vector<bool> out;
	out.reserve(state.people.size());
	for (const Person &person : state.people) {
		out.push_back(person.health > 0);
	}
	return out;
}

void count(State &state, const std::vector<bool> &before) {
	for (const Shot &shot : state.shots) {
		if (shot.by != kThePlayer) {
			continue;
		}
		add(state.tally.shots);
		if (shot.who == kNobody || shot.who >= state.people.size()) {
			continue;
		}
		add(state.tally.hits);
		const Person &person = state.people[shot.who];
		const bool killed = shot.who < before.size() && before[shot.who] && person.health <= 0;
		if (!killed) {
			continue;
		}
		add(state.tally.kills);
		if (person.parts[kHead] <= 0) {
			add(state.tally.headShots);
		}
		// Seen in the game of one who faced away: whether one who had heard something counts is ours.
		if (!person.mind.alarmed && !person.mind.roused) {
			add(state.tally.stealthKills);
		}
	}
}

}  // namespace socom::sim
