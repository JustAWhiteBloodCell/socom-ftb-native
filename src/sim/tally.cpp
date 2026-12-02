#include "sim/tally.h"

#include "sim/story.h"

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

int stealthGrade(const State &state) {
	constexpr std::uint32_t kAlarms = 0x52C32394;  // the mission's variable that scripts count them in
	const Tally &t = state.tally;
	// What the game takes 1 away for each of is not known, so nothing is.
	const int sum = 50 + 4 * t.stealthCqbKills + 3 * t.stealthKills + 2 * t.cqbKills - 25 * static_cast<int>(value(state, kAlarms));
	return std::clamp(sum, 0, 100);
}

int teamworkGrade(const State &state) {
	constexpr int kBase = 90, kHasFired = 40;
	return std::clamp(kBase + state.tally.commands - (state.tally.shots > 0 ? kHasFired : 0), 0, 100);
}

char letterOf(int grade) { return grade >= 75 ? 'A' : grade >= 50 ? 'B' : grade >= 25 ? 'C' : 'D'; }

}  // namespace socom::sim
