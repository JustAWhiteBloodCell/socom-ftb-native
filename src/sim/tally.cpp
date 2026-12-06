#include "sim/tally.h"

#include "sim/story.h"

#include <algorithm>
#include <cstdint>


namespace socom::sim {

namespace {

void add(std::uint16_t &counter) { counter = static_cast<std::uint16_t>(std::min<int>(counter + 1, UINT16_MAX)); }

// A torso that ran out takes every limb with it and leaves the head (combat's hurtBody); one that a limb's overflow killed keeps the other limbs.
bool throughTorso(const Person &person) {
	return person.parts[kHead] > 0 && std::ranges::none_of(kLimbs, [&](std::size_t limb) { return person.parts[limb] > 0; });
}

}  // namespace

std::vector<bool> alive(const State &state) {
	std::vector<bool> out;
	out.reserve(state.people.size());
	for (const Person &person : state.people) {
		out.push_back(person.health > 0);
	}
	return out;
}

void count(State &state, const std::vector<bool> &before, std::uint32_t mate) {
	for (const Shot &shot : state.shots) {
		if (shot.by == mate && mate != kNobody) {
			add(state.tally.mateShots);
			const bool killed = shot.who < state.people.size() && shot.who < before.size() && before[shot.who] && state.people[shot.who].health <= 0;
			if (killed && state.people[shot.who].parts[kHead] <= 0) {
				add(state.tally.mateHeadShots);
			} else if (killed && throughTorso(state.people[shot.who])) {
				add(state.tally.mateTorsoKills);
			}
			continue;
		}
		if (shot.by != kThePlayer) {
			continue;
		}
		add(state.tally.shots);
		if (shot.who == kNobody || shot.who >= state.people.size()) {
			continue;
		}
		add(state.tally.hits);
		const Person &person = state.people[shot.who];
		// docs/re/gameplay-stats.md: hostages and the like, each hit; whether the teammate is one of them is not known, and it is not.
		if ((person.side & kEnemy) == 0 && shot.who != mate) {
			add(state.tally.innocentHits);
		}
		const bool killed = shot.who < before.size() && before[shot.who] && person.health <= 0;
		if (!killed) {
			continue;
		}
		add(state.tally.kills);
		if (person.parts[kHead] <= 0) {
			add(state.tally.headShots);
		} else if (throughTorso(person)) {
			add(state.tally.torsoKills);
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
	// The game takes 1 for each of a count that grows by 3 for each enemy who notices.
	const int sum = 50 + 4 * t.stealthCqbKills + 3 * t.stealthKills + 2 * t.cqbKills - 3 * t.noticed - 25 * static_cast<int>(value(state, kAlarms));
	return std::clamp(sum, 0, 100);
}

int teamworkGrade(const State &state) {
	constexpr int kBase = 90, kHasFired = 40;
	const bool fired = state.tally.shots > 0 || state.tally.mateShots > 0;
	return std::clamp(kBase + state.tally.commands - (fired ? kHasFired : 0), 0, 100);
}

int accuracyGrade(const State &state) {
	constexpr int kBase = 25, kPerHead = 4, kPerTorso = 3, kPerInnocent = 5;
	const Tally &t = state.tally;
	if (t.shots == 0 && t.mateShots == 0) {
		return 100;
	}
	return std::clamp(kBase + kPerHead * (t.headShots + t.mateHeadShots) + kPerTorso * (t.torsoKills + t.mateTorsoKills) - kPerInnocent * t.innocentHits, 0, 100);
}

int objectivesGrade(Pool primary, Pool secondary, Pool bonus) {
	// In single precision and in this order, as the game's, so that its roundings come out the same.
	constexpr float kPrimary = 0.7F, kSecondary = 0.23F, kBonus = 0.07F, kWhole = 100;
	const auto part = [](Pool pool) { return pool.all == 0 ? 0.0F : static_cast<float>(pool.done) / static_cast<float>(pool.all); };
	float weight = kPrimary;
	if (secondary.all == 0) {
		weight += kSecondary;
	}
	if (bonus.all == 0) {
		weight = kBonus + weight;
	}
	const float sum = part(primary) * weight + part(secondary) * kSecondary + part(bonus) * kBonus;
	return std::clamp(static_cast<int>(sum * kWhole), 0, 100);
}

int objectivesGrade(const Story &story, const State &state) {
	Pool primary, secondary, bonus;
	for (std::size_t i = 0; i < story.mission.objectives.size(); ++i) {
		const auto &objective = story.mission.objectives[i];
		if (objective.variable == 0 || (objective.bonus && !story.mission.madeUp)) {
			continue;
		}
		const Standing now = standing(story, state, i);
		const int done = now == Standing::Done || now == Standing::Failed ? 1 : 0;
		// One that does not count yet is left out, but for a bonus one, which never does.
		if (!objective.bonus && objective.active != 0 && value(state, objective.active) == 0 && done == 0) {
			continue;
		}
		Pool &pool = objective.bonus ? bonus : objective.primary ? primary : secondary;
		pool.all += 1;
		pool.done += done;
	}
	// The game makes up the bonus ones of the place's template in a mission of the campaign too, and nothing there does them.
	if (!story.mission.madeUp) {
		bonus = {0, 1};
	}
	return objectivesGrade(primary, secondary, bonus);
}

Grades gradesOf(const Story &story, const State &state) {
	Grades out{stealthGrade(state), accuracyGrade(state), teamworkGrade(state), objectivesGrade(story, state), 0};
	out.overall = overallGrade(out.accuracy, out.stealth, out.teamwork, out.objectives);
	return out;
}

int overallGrade(int accuracy, int stealth, int teamwork, int objectives) { return (5 * accuracy + 5 * stealth + 25 * teamwork + 65 * objectives) / 100; }

char letterOf(int grade) { return grade >= 75 ? 'A' : grade >= 50 ? 'B' : grade >= 25 ? 'C' : 'D'; }

}  // namespace socom::sim
