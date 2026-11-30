#include "sim/ai.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "sim/ai_way.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

Vector over(const Vector &feet, float up) { return {feet[0], feet[1] + up, feet[2]}; }
float between(const Vector &a, const Vector &b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }
float bearing(const Vector &from, const Vector &to) { return std::atan2(to[0] - from[0], to[2] - from[2]); }
float apart(float a, float b) { return std::abs(std::remainder(a - b, 2 * rules::kHalfTurn)); }

float line(float at, float from, float to, float low, float high) { return low + (high - low) * std::clamp((at - from) / (to - from), 0.0f, 1.0f); }

// What of the player is looked and shot at.
Vector middle(const Player &player) { return over(player.position, rules::kMiddles[static_cast<std::size_t>(player.stance)]); }
Vector eyes(const Person &person) { return over(person.position, rules::kTheirEyes); }

const Arsenal::Body *bodyOf(const Arsenal &arsenal, const Person &person) {
	const auto found = arsenal.bodies.find(person.type);
	return found == arsenal.bodies.end() ? nullptr : &found->second;
}

// Whether they do anything at all.
bool acts(const Arsenal &arsenal, const Person &person) {
	const Arsenal::Body *body = bodyOf(arsenal, person);
	return body != nullptr && body->hostile && person.health > 0 && !person.restrained && !person.asleep;
}

void turnTo(Person &person, float heading) {
	person.mind.turning = true;
	person.mind.heading = heading;
}

// To look at something for a while.
void attend(Person &person, float heading) {
	turnTo(person, heading);
	person.mind.stop = rules::kLooks;
}

// Those with most points are awake, and no more than so many. What part of the level can be seen from where is not known, so all of it.
void wake(const Arsenal &arsenal, State &state) {
	const Player &player = state.player;
	std::vector<std::pair<int, std::size_t>> most;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		Person &person = state.people[i];
		const Arsenal::Body *body = bodyOf(arsenal, person);
		if (body == nullptr || !body->hostile || person.health <= 0) {
			continue;
		}
		const float x = person.position[0] - player.position[0], up = std::abs(person.position[1] - player.position[1]), z = person.position[2] - player.position[2], away = std::hypot(x, z);
		int points = 0;
		if (away < rules::kFarthest && up < rules::kFarthest) {
			const auto near = std::ranges::find_if(rules::kNearness, [&](const rules::Nearness &one) { return away < one.radius && up <= one.height; });
			points = near == rules::kNearness.end() ? 0 : near->points;
			const float s = std::sin(player.yaw), c = std::cos(player.yaw);
			const float right = -x * c + z * s - rules::kEyeRight, ahead = x * s + z * c + rules::kViewBack;
			if (up <= rules::kFarthestUp && ahead > 0 && std::abs(std::atan2(right, ahead)) <= rules::kViewAngle) {
				points += rules::kInViewPoints;
			}
			points += 1 + (person.asleep ? 0 : rules::kAwakePoints);
			if (!person.mind.counted) {
				points += rules::kFirstPoints;
				person.mind.counted = true;
			}
		}
		person.asleep = true;
		if (points >= rules::kLeastPoints) {
			most.emplace_back(points, i);
		}
	}
	// Of those with as many the later one.
	std::ranges::sort(most, std::greater<>{});
	for (std::size_t i = 0; i < most.size() && i < rules::kMostAwake; ++i) {
		state.people[most[i].second].asleep = false;
	}
}

bool views(const Ground &ground, const Person &person, const Vector &at, float angle) {
	return apart(bearing(person.position, at), person.yaw) <= angle && ground.open(eyes(person), at) >= 1;
}

bool seesPlayer(const Ground &ground, const Arsenal &arsenal, const State &state, const Person &person) {
	const Vector at = middle(state.player);
	const float away = between(person.position, state.player.position);
	if (!person.mind.alarmed) {
		return away <= rules::kSight && views(ground, person, at, rules::kSightAngle);
	}
	const auto &gun = bodyOf(arsenal, person)->gun;
	return away <= std::max(rules::kSight, gun ? std::min(gun->farthest, rules::kFight) : 0) && ground.open(eyes(person), at) >= 1;
}

// Who it is told to turns to who tells.
void tell(const Arsenal &arsenal, State &state, std::size_t who) {
	const Vector from = state.people[who].position;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		Person &other = state.people[i];
		if (i != who && !other.mind.alarmed && acts(arsenal, other) && between(from, other.position) <= rules::kTold) {
			attend(other, bearing(other.position, from));
		}
	}
}

void listen(const State &state, Person &person) {
	const Vector &player = state.player.position;
	const float away = between(person.position, player);
	const bool steps = std::hypot(state.player.velocity[0], state.player.velocity[1]) > rules::kLoudSpeed && away <= rules::kStepsHeard;
	if (steps || (!state.shots.empty() && away <= rules::kShotsHeard)) {
		attend(person, bearing(person.position, player));
	}
	for (const Vector &blast : state.blasts) {
		if (between(person.position, blast) <= rules::kBlastsHeard) {
			attend(person, bearing(person.position, blast));
		}
	}
}

void shoot(const Ground &ground, const Arsenal &arsenal, State &state, Person &person, const Arsenal::Gun &gun, std::vector<Shot> &shots) {
	Mind &mind = person.mind;
	if (mind.burst == 0) {
		mind.burst = static_cast<std::uint8_t>(rules::kTheirBurst + static_cast<int>(chance(state.random) * rules::kTheirBurstMore));
	}
	--mind.burst;
	mind.wait = mind.burst > 0 ? std::max(gun.interval, rules::kTheirInterval) : rules::kBetweenBursts + chance(state.random) * rules::kBetweenBurstsMore;
	const Vector from = over(person.position, rules::kTheirMuzzle);
	Vector to = middle(state.player);
	const float away = between(from, to);
	const float going = std::hypot(state.player.velocity[0], state.player.velocity[1]) / rules::kSpeeds[0].forward;
	const bool hit = chance(state.random) < line(away, 0, rules::kSight, rules::kHitsNear, rules::kHitsFar) * line(going, 0, 1, 1, rules::kHitsGoing);
	if (hit) {
		constexpr std::array<std::size_t, 5> kOthers{0, 1, 2, 4, 5};
		const float which = chance(state.random);
		const std::size_t part = which < rules::kTorsoShare ? kTorso : kOthers[std::min<std::size_t>(static_cast<std::size_t>((which - rules::kTorsoShare) / (1 - rules::kTorsoShare) * 5), 4)];
		hurt(arsenal.player, state.player, part, gun.pointsAt(away));
	} else {
		// Past them, on one side or the other, and on to what is behind.
		const float aside = (chance(state.random) < 0.5f ? -1.0f : 1.0f) * rules::kMisses, yaw = bearing(from, to);
		to = {to[0] + aside * std::cos(yaw), to[1] + aside * (chance(state.random) - 0.5f), to[2] - aside * std::sin(yaw)};
		const float further = (away + rules::kMissesBy) / away;
		to = {from[0] + (to[0] - from[0]) * further, from[1] + (to[1] - from[1]) * further, from[2] + (to[2] - from[2]) * further};
		const float open = ground.open(from, to);
		to = {from[0] + (to[0] - from[0]) * open, from[1] + (to[1] - from[1]) * open, from[2] + (to[2] - from[2]) * open};
	}
	shots.push_back({from, to, hit ? kThePlayer : kNobody, static_cast<std::uint32_t>(&person - state.people.data())});
}

// Who sees someone fall turns round a while later.
void fallen(const Ground &ground, const Arsenal &arsenal, State &state) {
	for (Person &person : state.people) {
		if (person.health > 0 || person.mind.fell) {
			continue;
		}
		person.mind = {};
		person.mind.fell = true;
		for (Person &other : state.people) {
			const bool near = between(person.position, other.position) <= rules::kSight;
			if (near && !other.mind.alarmed && other.mind.startled <= 0 && acts(arsenal, other) && views(ground, other, over(person.position, rules::kMiddles[2]), rules::kSightAngle)) {
				other.mind.startled = rules::kStartled + chance(state.random) * rules::kStartled;
			}
		}
	}
}

bool taken(const State &state, std::size_t who, const Vector &at) {
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const Person &other = state.people[i];
		// One may leave a place that is too near, and not come nearer.
		if (i != who && other.health > 0 && between(other.position, at) < rules::kBeside && between(other.position, at) < between(other.position, state.people[who].position)) {
			return true;
		}
	}
	return false;
}

// Goes to a place, over the grid.
void go(const Ground &ground, const formats::AiGrid &grid, State &state, std::size_t who, const Vector &aim, float speed) {
	Person &person = state.people[who];
	Mind &mind = person.mind;
	mind.plan = std::max(mind.plan - rules::kStep, 0.0f);
	const auto left = [&] { return std::hypot(mind.goal[0] - person.position[0], mind.goal[1] - person.position[2]); };
	if (mind.plan <= 0 || (mind.going && left() < rules::kThere)) {
		mind.plan = rules::kPlans;
		const auto way = wayTo(grid, ground, person.position, aim);
		mind.going = way.has_value();
		mind.goal = way.value_or(std::array<float, 2>{});
	}
	if (!mind.going || left() < 1e-3f) {
		return;
	}
	const float far = std::min(speed * rules::kStep, left()), yaw = std::atan2(mind.goal[0] - person.position[0], mind.goal[1] - person.position[2]);
	Vector to{person.position[0] + far * std::sin(yaw), person.position[1], person.position[2] + far * std::cos(yaw)};
	const auto support = ground.support(to[0], to[2], person.position[1] + rules::kClimb);
	if (!support || person.position[1] - support->feet > rules::kClimb) {
		mind.going = false;
		return;
	}
	to[1] = support->feet;
	turnTo(person, yaw);
	if (!taken(state, who, to)) {
		person.position = to;
	}
}

// From place to place, and stands for a while at each. Who sees the player.
void fight(const Ground &ground, const formats::AiGrid &grid, State &state, std::size_t who) {
	Person &person = state.people[who];
	Mind &mind = person.mind;
	mind.stay = std::max(mind.stay - rules::kStep, 0.0f);
	mind.ask = std::max(mind.ask - rules::kStep, 0.0f);
	if (mind.placed) {
		const bool arrived = std::hypot(mind.place[0] - person.position[0], mind.place[1] - person.position[2]) < rules::kThere;
		if (!arrived && mind.stay > 0) {
			go(ground, grid, state, who, {mind.place[0], person.position[1], mind.place[1]}, rules::kFightRun);
		}
		if (arrived || !mind.going) {
			mind.placed = mind.going = false;
			mind.stay = rules::kFightStand;
		}
		return;
	}
	mind.going = false;
	// Not in the middle of a burst.
	if (mind.stay > 0 || mind.burst > 0) {
		return;
	}
	if (mind.ask <= 0) {
		mind.ask = rules::kFightAsks;
		if (chance(state.random) < rules::kFightStands) {
			mind.stay = rules::kFightShoots;
			return;
		}
	}
	const auto place = placeToFight(grid, person.position, state.player.position, state.random);
	mind.placed = place.has_value();
	mind.place = place.value_or(std::array<float, 2>{});
	mind.stay = place ? rules::kFightGivesUp : rules::kFightStand;
	mind.plan = 0;
}

// To and fro between the points of a route, and stands for a while at each.
void patrol(const Ground &ground, const formats::AiGrid &grid, const formats::Regions::Route &route, State &state, std::size_t who) {
	Person &person = state.people[who];
	Mind &mind = person.mind;
	if (mind.stop > 0) {
		mind.stop = std::max(mind.stop - rules::kStep, 0.0f);
		mind.going = false;
		return;
	}
	if (mind.point >= route.points.size()) {
		mind.point = 0;
		return;
	}
	const std::array<float, 2> &to = route.points[mind.point];
	const float left = std::hypot(to[0] - person.position[0], to[1] - person.position[2]);
	if (left < rules::kThere) {
		mind.stop = rules::kStops + chance(state.random) * rules::kStopsMore;
		mind.going = false;
		mind.plan = 0;
		mind.back = mind.point + 1 >= route.points.size() || (mind.back && mind.point > 0);
		mind.point = route.points.size() < 2 ? 0 : mind.back ? mind.point - 1 : mind.point + 1;
		return;
	}
	// The middle of its cell is not where the point is.
	if (left < formats::AiGrid::kCell) {
		mind.goal = to;
		mind.going = true;
		mind.plan = rules::kPlans;
	}
	go(ground, grid, state, who, {to[0], person.position[1], to[1]}, rules::kTheirWalk);
}

}  // namespace

float noticingTime(float distance) { return line(distance, 45, 120, 0.05f, 0.5f); }

float aimingTime(float distance) { return line(distance, 45, 90, 0.15f, 1.5f); }

void think(const Ground &ground, const formats::AiGrid &grid, const Arsenal &arsenal, State &state, std::span<const formats::Regions::Route> routes) {
	wake(arsenal, state);
	fallen(ground, arsenal, state);
	std::vector<Shot> shots;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		Person &person = state.people[i];
		Mind &mind = person.mind;
		if (!acts(arsenal, person)) {
			mind.going = false;
			continue;
		}
		const float away = between(person.position, state.player.position);
		const bool sees = state.player.health > 0 && seesPlayer(ground, arsenal, state, person);
		mind.watched = sees ? std::min(mind.watched + rules::kStep, 1.0f) : 0;
		mind.unseen = sees || !mind.alarmed ? 0 : mind.unseen + rules::kStep;
		mind.wait = std::max(mind.wait - rules::kStep, 0.0f);
		if (!mind.alarmed && mind.watched >= noticingTime(away)) {
			mind.alarmed = true;
			mind.startled = 0;
			mind.wait = aimingTime(away);
			mind.plan = 0;
			// Shoots first, as soon as it is measured that they do.
			mind.placed = false;
			mind.stay = mind.wait + rules::kFightStand;
			tell(arsenal, state, i);
		} else if (mind.alarmed && (mind.unseen >= rules::kForgets || state.player.health <= 0)) {
			mind.alarmed = mind.going = mind.placed = false;
			mind.burst = 0;
			mind.unseen = 0;
		}
		if (!mind.alarmed && state.player.health > 0) {
			listen(state, person);
		}
		if (mind.startled > 0) {
			mind.startled -= rules::kStep;
			if (mind.startled <= 0) {
				mind.startled = 0;
				attend(person, std::remainder(person.yaw + rules::kHalfTurn, 2 * rules::kHalfTurn));
			}
		}
		const auto &gun = bodyOf(arsenal, person)->gun;
		if (mind.alarmed) {
			// Who does not see the player goes to them.
			if (gun && sees) {
				fight(ground, grid, state, i);
			} else if (gun && away > rules::kNearEnough) {
				mind.placed = false;
				mind.stay = 0;
				go(ground, grid, state, i, state.player.position, rules::kTheirRun);
			} else {
				mind.going = false;
			}
			if (sees && !mind.going) {
				turnTo(person, bearing(person.position, state.player.position));
			}
		}
		if (!mind.alarmed && mind.route < routes.size() && mind.startled <= 0 && mind.watched <= 0) {
			patrol(ground, grid, routes[mind.route], state, i);
		} else if (!mind.alarmed) {
			mind.going = false;
		}
		if (mind.turning) {
			const float left = std::remainder(mind.heading - person.yaw, 2 * rules::kHalfTurn), most = rules::kTheirTurn * rules::kStep;
			mind.turning = std::abs(left) > most;
			person.yaw = std::remainder(person.yaw + std::clamp(left, -most, most), 2 * rules::kHalfTurn);
		}
		const bool aims = apart(bearing(person.position, state.player.position), person.yaw) <= rules::kAims;
		if (mind.alarmed && sees && !mind.going && gun && mind.wait <= 0 && aims && shots.size() + state.shots.size() < kMostShots && state.player.health > 0) {
			shoot(ground, arsenal, state, person, *gun, shots);
		}
	}
	state.shots.insert(state.shots.end(), shots.begin(), shots.end());
}

}  // namespace socom::sim
