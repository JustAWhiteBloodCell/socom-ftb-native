#include "callouts.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "sim/rules.h"

namespace socom::apps {

namespace {

using formats::Voice;

// How long nobody says the same again, in seconds.
constexpr std::array<std::pair<std::size_t, float>, 17> kGaps{{{Voice::kTargetDown, 15},
															   {Voice::kSighted, 20},
															   {Voice::kSighted + 1, 20},
															   {Voice::kSighted + 2, 20},
															   {Voice::kSighted + 3, 20},
															   {Voice::kSighted + 4, 20},
															   {Voice::kSighted + 5, 20},
															   {Voice::kSighted + 6, 20},
															   {Voice::kSighted + 7, 20},
															   {Voice::kHurt, 1.25F},
															   {Voice::kDeath, 1.5F},
															   {Voice::kContact, 20},
															   {Voice::kFires, 45},
															   {Voice::kHears, 10},
															   {Voice::kCalm, 10},
															   {Voice::kReply, 0},
															   {Voice::kReplyMove, 0}}};
constexpr float kSometimes = 0.25F;

float gapOf(std::size_t what) {
	const auto found = std::ranges::find(kGaps, what, &std::pair<std::size_t, float>::first);
	return found == kGaps.end() ? 0 : found->second;
}

float pointsOf(const sim::Person &person) {
	float out = person.health;
	for (std::size_t i = 0; i < person.parts.size(); ++i) {
		out += person.parts[i] + person.armour[i];
	}
	return out;
}

bool hostile(const sim::Person &person) { return (person.side & sim::kEnemy) != 0 && (person.side & sim::kFriend) == 0; }

}  // namespace

void Callouts::say(const sim::Person &person, std::size_t what, float chance, std::vector<Said> &out) {
	const auto voice = voices_.find(person.type);
	if (voice == voices_.end() || voice->second.sounds[what] == 0) {
		return;
	}
	if (said_[what] && static_cast<float>(steps_ - *said_[what]) * sim::rules::kStep < gapOf(what)) {
		return;
	}
	if (chance < 1) {
		random_ = random_ * 1'664'525 + 1'013'904'223;
		if (static_cast<float>(random_ >> 16) / 65536 >= chance) {
			return;
		}
	}
	said_[what] = steps_;
	out.push_back({voice->second.sounds[what], person.position});
}

bool Callouts::sees(const sim::Ground &ground, const sim::Person &person, const sim::Person &other) const {
	const float x = other.position[0] - person.position[0], z = other.position[2] - person.position[2];
	if (std::hypot(x, z) > sim::rules::kSight || std::abs(std::remainder(std::atan2(x, z) - person.yaw, 2 * sim::rules::kHalfTurn)) > sim::rules::kSightAngle) {
		return false;
	}
	const auto over = [](const sim::Vector &feet, float up) { return sim::Vector{feet[0], feet[1] + up, feet[2]}; };
	return ground.open(over(person.position, sim::rules::kTheirEyes), over(other.position, sim::rules::kMiddles[static_cast<std::size_t>(other.stance)])) >= 1;
}

std::vector<Callouts::Said> Callouts::heard(const sim::Ground &ground, const sim::State &state, std::uint32_t teammate) {
	std::vector<Said> out;
	++steps_;
	const auto mate = teammate == 0 ? state.people.end() : std::ranges::find(state.people, teammate, &sim::Person::name);
	const bool there = mate != state.people.end() && mate->health > 0;
	const bool same = known_.size() == state.people.size();
	known_.resize(state.people.size());
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const sim::Person &person = state.people[i];
		Known &before = known_[i];
		const bool alive = person.health > 0, alarmed = person.mind.alarmed, startled = person.mind.startled > 0;
		const float points = pointsOf(person);
		if (same && before.alive && !alive) {
			say(person, Voice::kDeath, 1, out);
			if (there && hostile(person)) {
				say(*mate, Voice::kTargetDown, 1, out);
			}
		} else if (same && alive && points < before.points) {
			say(person, Voice::kHurt, 1, out);
		} else if (same && !before.alive && alive) {
			// Healed. The program asks for 44 too, at once; which of the two is heard is not known, and this one is ours.
			say(person, Voice::kHealed, 1, out);
		}
		if (same && alive && hostile(person)) {
			if (alarmed && !before.alarmed) {
				// Once by those of a group.
				const bool first = person.group == sim::kNoGroup || !std::ranges::contains(shouted_, person.group);
				if (first) {
					shouted_.push_back(person.group);
					say(person, Voice::kContact, 1, out);
				}
			} else if (!alarmed && before.alarmed) {
				say(person, Voice::kCalm, kSometimes, out);
			} else if (!alarmed && startled && !before.startled) {
				say(person, Voice::kHears, kSometimes, out);
			}
		}
		before.points = points;
		before.alive = alive;
		before.alarmed = alarmed;
		before.startled = startled;
	}
	// Who the player begins to restrain says so.
	if (state.player.acting == sim::Act::Restrain && acting_ != sim::Act::Restrain && state.player.actingOn < state.people.size()) {
		say(state.people[state.player.actingOn], Voice::kRestrained, 1, out);
	}
	acting_ = state.player.acting;
	if (!there) {
		return out;
	}
	const auto who = static_cast<std::uint32_t>(mate - state.people.begin());
	// Where it was sent, once it is there; not when another order took it elsewhere.
	Known &mine = known_[who];
	const sim::Mind &mind = mate->mind;
	if (same && mine.sent && !mind.sent && std::hypot(mind.place[0] - mate->position[0], mind.place[1] - mate->position[2]) < sim::rules::kSentNear) {
		say(*mate, Voice::kArrived, 1, out);
	}
	mine.sent = mind.sent;
	if (std::ranges::contains(state.shots, who, &sim::Shot::by)) {
		say(*mate, Voice::kFires, 1, out);
	}
	// One of the others in a step, which is soon enough.
	next_ = next_ + 1 < state.people.size() ? next_ + 1 : 0;
	const sim::Person &other = state.people[next_];
	if (!known_[next_].sighted && hostile(other) && other.health > 0 && !other.asleep && !other.surrendered && !other.restrained && sees(ground, *mate, other)) {
		known_[next_].sighted = true;
		// The others of the group are no news.
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			known_[i].sighted = known_[i].sighted || (other.group != sim::kNoGroup && state.people[i].group == other.group);
		}
		// By where it is from the player: north, which is towards -z, then east, and so on.
		const float x = other.position[0] - state.player.position[0], z = other.position[2] - state.player.position[2];
		const int part = static_cast<int>(std::lround(std::atan2(x, -z) / (std::numbers::pi_v<float> / 4)));
		say(*mate, Voice::kSighted + static_cast<std::size_t>((part + 8) % 8), 1, out);
	}
	return out;
}

std::optional<Callouts::Said> Callouts::ordered(const sim::State &state, std::uint32_t teammate, sim::Order order) {
	const auto mate = teammate == 0 ? state.people.end() : std::ranges::find(state.people, teammate, &sim::Person::name);
	std::vector<Said> out;
	if (mate != state.people.end() && mate->health > 0) {
		if (order == sim::Order::MoveTo) {
			say(*mate, Voice::kReplyMove, 1, out);
		} else if (order == sim::Order::Cover || order == sim::Order::Plant) {
			say(*mate, Voice::kReply, 1, out);
		}
	}
	return out.empty() ? std::nullopt : std::optional(out.front());
}

void Callouts::clear() {
	known_.clear();
	shouted_.clear();
	said_ = {};
	acting_ = sim::Act::None;
}

}  // namespace socom::apps
