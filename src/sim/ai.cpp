#include "sim/ai.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <functional>

#include "sim/ai_way.h"
#include "sim/ai_doors.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

using Doors = std::span<const std::uint32_t>;  // the nodes of those that are shut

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
	return hostile(arsenal, person) && person.health > 0 && !person.restrained && !person.surrendered && !person.asleep;
}
bool helps(const Arsenal &arsenal, const Person &person) {
	return allied(arsenal, person) && person.health > 0 && !person.restrained && !person.surrendered && !person.asleep;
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
// Without points (rules::Waking) nobody sleeps again.
void wake(const Arsenal &arsenal, const rules::Waking &waking, State &state) {
	const Player &player = state.player;
	std::vector<std::pair<int, std::size_t>> most;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		Person &person = state.people[i];
		// Friends and those who do not fight count too.
		if ((!hostile(arsenal, person) && person.group == kNoGroup) || person.health <= 0) {
			continue;
		}
		const float x = person.position[0] - player.position[0], up = std::abs(person.position[1] - player.position[1]), z = person.position[2] - player.position[2], away = std::hypot(x, z);
		if (!waking.points) {
			continue;
		}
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

// By the game's rule (rules::Waking) a shot wakes whoever is within how far it is heard of who fired it, and whoever is within how
// far its strike is heard of where it struck, in three dimensions and through walls; not who fired it (gameplay-ai.md, "Who is
// awake"). Ours: each is heard in the step it is fired, where the game's noise lasts 0.25 s, and what is fired to go off has no strike.
void hear(const Arsenal &arsenal, const rules::Waking &waking, State &state) {
	if (!waking.heard) {
		return;
	}
	for (const Shot &shot : state.shots) {
		float heard = 0, struck = 0;
		Vector at{};
		if (shot.by == kThePlayer) {
			const bool second = state.player.second;
			heard = second ? arsenal.secondHeard : arsenal.heard;
			struck = second ? arsenal.secondStruck : arsenal.struck;
			at = state.player.position;
		} else if (shot.by < state.people.size()) {
			const Person &shooter = state.people[shot.by];
			if (const Arsenal::Body *body = bodyOf(arsenal, shooter); body != nullptr && body->gun) {
				heard = body->gun->heard;
				struck = body->gun->struck;
			}
			at = shooter.position;
		}
		const bool strikes = between(shot.from, shot.to) > 1.5f;
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			Person &person = state.people[i];
			if (i != shot.by && person.health > 0 && (between(person.position, at) < heard || (strikes && between(person.position, shot.to) < struck))) {
				person.asleep = false;
			}
		}
	}
}

bool views(const Ground &ground, const Person &person, const Vector &at, float angle) {
	return apart(bearing(person.position, at), person.yaw) <= angle && ground.open(eyes(person), at) >= 1;
}

// Whom one looks and shoots at.
struct Foe {
	std::uint32_t who = kThePlayer;
	Vector feet{}, middle{};
	float speed = 0;
	float hits = 1;  // how many more of the shots than usual
};

Foe playerAsFoe(const Player &player) { return {kThePlayer, player.position, middle(player), std::hypot(player.velocity[0], player.velocity[1]), 1}; }
Foe asFoe(const State &state, std::size_t who) {
	const Person &person = state.people[who];
	return {static_cast<std::uint32_t>(who), person.position, over(person.position, rules::kMiddles[static_cast<std::size_t>(person.stance)]), person.mind.going ? person.mind.speed : 0, 1};
}

bool sees(const Ground &ground, const Arsenal &arsenal, const State &state, const Person &person, const Foe &foe) {
	const float away = between(person.position, foe.feet);
	if (throughSmoke(state, eyes(person), foe.middle)) {
		return false;
	}
	if (!person.mind.alarmed) {
		return away <= rules::kSight && views(ground, person, foe.middle, rules::kSightAngle);
	}
	const auto &gun = bodyOf(arsenal, person)->gun;
	return away <= std::max(rules::kSight, gun ? std::min(gun->farthest, rules::kFight) : 0) && ground.open(eyes(person), foe.middle) >= 1;
}

// The nearest of the player, the teammate and friends whom an enemy sees, and of enemies whom a friend does.
std::optional<Foe> seen(const Ground &ground, const Arsenal &arsenal, const State &state, const Person &person, std::size_t mate) {
	std::optional<Foe> out;
	const auto look = [&](const Foe &foe) {
		if ((!out || between(person.position, foe.feet) < between(person.position, out->feet)) && sees(ground, arsenal, state, person, foe)) {
			out = foe;
		}
	};
	const bool against = hostile(arsenal, person);
	if (against && state.player.health > 0) {
		look(playerAsFoe(state.player));
	}
	if (against && mate < state.people.size() && state.people[mate].health > 0) {
		look(asFoe(state, mate));
	}
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		if (i != mate && (against ? helps(arsenal, state.people[i]) : acts(arsenal, state.people[i]))) {
			look(asFoe(state, i));
		}
	}
	return out;
}

// Who it is told to turns to who tells.
void tell(const Arsenal &arsenal, State &state, std::size_t who) {
	const Vector from = state.people[who].position;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		Person &other = state.people[i];
		const bool same = hostile(arsenal, state.people[who]) ? acts(arsenal, other) : helps(arsenal, other);
		if (i != who && !other.mind.alarmed && same && between(from, other.position) <= rules::kTold) {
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

// others: between two of whom neither is the player or the teammate.
void shoot(const Ground &ground, const Arsenal &arsenal, State &state, Person &person, const Arsenal::Gun &gun, const Foe &foe, std::vector<Shot> &shots, bool others) {
	Mind &mind = person.mind;
	if (mind.burst == 0) {
		mind.burst = static_cast<std::uint8_t>(rules::kTheirBurst + static_cast<int>(chance(state.random) * rules::kTheirBurstMore));
	}
	--mind.burst;
	mind.wait = mind.burst > 0 ? std::max(gun.interval, rules::kTheirInterval) : rules::kBetweenBursts + chance(state.random) * rules::kBetweenBurstsMore;
	const Vector from = over(person.position, rules::kTheirMuzzle);
	Vector to = foe.middle;
	const float away = between(from, to);
	const float going = foe.speed / rules::kSpeeds[0].forward;
	const bool hit = chance(state.random) < line(away, 0, rules::kSight, rules::kHitsNear, rules::kHitsFar) * line(going, 0, 1, 1, rules::kHitsGoing) * foe.hits;
	if (hit) {
		constexpr std::array<std::size_t, 5> kOthers{0, 1, 2, 4, 5};
		const float which = chance(state.random);
		const std::size_t part = which < rules::kTorsoShare ? kTorso : kOthers[std::min<std::size_t>(static_cast<std::size_t>((which - rules::kTorsoShare) / (1 - rules::kTorsoShare) * 5), 4)];
		if (foe.who == kThePlayer) {
			hurt(arsenal.player, state.player, part, gun.pointsAt(away));
		} else if (others) {
			state.people[foe.who].health = std::max(state.people[foe.who].health - rules::kHitBetweenOthers, 0.0f);
		} else if (const Arsenal::Body *body = bodyOf(arsenal, state.people[foe.who]); body != nullptr) {
			// The teammate loses as much as the player.
			hurt(*body, state.people[foe.who], part, gun.pointsAt(away) * (hostile(arsenal, state.people[foe.who]) ? 1 : rules::kToPlayer));
			flinch(arsenal, state.people[foe.who], part, state.random);
		}
	} else {
		// Past them, on one side or the other, and on to what is behind.
		const float aside = (chance(state.random) < 0.5f ? -1.0f : 1.0f) * rules::kMisses, yaw = bearing(from, to);
		to = {to[0] + aside * std::cos(yaw), to[1] + aside * (chance(state.random) - 0.5f), to[2] - aside * std::sin(yaw)};
		const float further = (away + rules::kMissesBy) / away;
		to = {from[0] + (to[0] - from[0]) * further, from[1] + (to[1] - from[1]) * further, from[2] + (to[2] - from[2]) * further};
		const float open = ground.open(from, to);
		to = {from[0] + (to[0] - from[0]) * open, from[1] + (to[1] - from[1]) * open, from[2] + (to[2] - from[2]) * open};
	}
	shots.push_back({from, to, hit ? foe.who : kNobody, static_cast<std::uint32_t>(&person - state.people.data())});
}

// After a shot: what is empty is filled again at once, and takes a while.
void reload(const Arsenal &arsenal, Person &person, const Arsenal::Gun &gun) {
	if (gun.rounds == 0 || ++person.mind.fired < gun.rounds) {
		return;
	}
	person.mind.fired = 0;
	person.mind.burst = 0;
	const Clip clip = kTheirReloads[person.stance == Stance::Crouching ? 1 : 0];
	person.flinch = std::ranges::contains(arsenal.falls, clip, &Arsenal::Fall::clip) ? clip : Clip::None;
	person.flinched = 0;
	person.reels = rules::kTheirReload;
}

// With what is held, at the player or the teammate, who is as hurt whatever they wear.
void strike(State &state, Person &person, std::uint32_t whom) {
	person.mind.wait = rules::kTheirBlows - rules::kTheirBlow;
	person.mind.burst = 0;
	person.flinch = kTheirBlowClip;
	person.flinched = 0;
	person.reels = rules::kTheirBlow;
	float &health = whom == kThePlayer ? state.player.health : state.people[whom].health;
	health = std::max(health - rules::kBlowTakes - chance(state.random) * rules::kBlowTakesMore, 0.0f);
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

// Who falls goes down faster each step until they are on what is under them, or stays where they were if nothing is.
constexpr float kOnPlane = 0.05f;  // ours: how far over a steep face's plane the feet may already be

// What holds someone at x and z: what they stand on, no higher than highest, or else a face too steep for that no higher than the
// feet, on whose plane the feet go as the game's teammate's do, 0 to 0.02 over it (gameplay-collision.md, "The teammate on steep
// ground"). Nobody is lifted onto such a face, and nobody falls through one to a floor under it.
std::optional<Ground::Support> holds(const Ground &ground, float x, float z, float highest, float feet) {
	const auto on = ground.stand(x, z, highest);
	const auto plane = ground.face(x, z, std::min(highest, feet + kOnPlane));
	return plane && (!on || plane->feet > on->feet) ? plane : on;
}

void drop(const Ground &ground, State &state) {
	for (Person &person : state.people) {
		if (person.fall >= 0) {
			continue;
		}
		const float from = person.position[1];
		person.fall = std::max(person.fall - rules::kGravity * rules::kStep, -rules::kFastest);
		person.position[1] = from + person.fall * rules::kStep;
		const auto under = holds(ground, person.position[0], person.position[2], from + 0.01f, from);
		if (!under || person.position[1] <= under->feet) {
			person.position[1] = under ? under->feet : from;
			person.fall = 0;
		}
	}
}

void restOne(const Ground &ground, Person &person) {
	if (person.health <= 0 || person.fall < 0 || person.mind.going) {
		return;
	}
	const auto on = holds(ground, person.position[0], person.position[2], person.position[1] + rules::kClimb, person.position[1]);
	if (!on || on->feet < person.position[1] - rules::kClimb) {
		person.fall = -rules::kGravity * rules::kStep;
		return;
	}
	if (!on->face || on->normal[1] >= rules::kGround) {
		person.slide = 0;
		person.position[1] = on->feet;
		return;
	}
	const auto step = slideDown(person.slide, on->normal, {0, 0}, 0);
	const Vector to{person.position[0] + step[0], person.position[1], person.position[2] + step[1]};
	const auto under = holds(ground, to[0], to[2], on->feet + rules::kClimb, on->feet);
	if (under && under->feet >= on->feet - rules::kClimb) {
		person.position = {to[0], under->feet, to[2]};
	} else {
		person.position = to;
		person.fall = -rules::kGravity * rules::kStep;
	}
}

// Who goes nowhere falls where nothing within a step holds them, and slides down a face too steep to stand on, with friction on
// all, as the game's teammate and enemies put on one do at once (gameplay-collision.md, "The teammate on steep ground").
void rest(const Ground &ground, State &state) {
	for (Person &person : state.people) {
		restOne(ground, person);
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

// A door that is shut before them: they stand and open it, unless another does.
bool meets(const Ground &ground, const Doors &doors, const State &state, Person &person) {
	if (doors.empty()) {
		return false;
	}
	Mind &mind = person.mind;
	const float x = mind.goal[0] - person.position[0], z = mind.goal[1] - person.position[2], left = std::hypot(x, z);
	// The next point of the way may be nearer than the door.
	const float part = rules::kOpensFrom / std::max(left, 1e-3f);
	const Vector from = over(person.position, rules::kTheirMuzzle);
	const auto struck = ground.struck(from, {from[0] + x * part, from[1], from[2] + z * part});
	if (!struck || struck->node == 0 || !std::ranges::contains(doors, struck->node)) {
		return false;
	}
	const bool another = std::ranges::contains(state.people, struck->node, [](const Person &one) { return one.mind.opens; });
	if (!another) {
		mind.opens = struck->node;
		mind.opening = rules::kTheirOpening;
		turnTo(person, std::atan2(x, z));
		if (person.flinch == Clip::None) {
			person.flinch = kOpensDoor;
			person.flinched = 0;
			person.reels = std::max(person.reels, rules::kTheirOpening);
		}
	}
	return true;
}

}  // namespace

bool isStep(const Ground &ground, const Vector &feet, const std::array<float, 2> &toward) {
	constexpr float kLook = 0.5f, kLow = 0.4f;
	for (float ahead = kLook; ahead <= rules::kWall; ahead += kLook) {
		const auto top = ground.stand(feet[0] + toward[0] * ahead, feet[2] + toward[1] * ahead, feet[1] + rules::kClimb);
		if (top && top->feet >= feet[1] + kLow) {
			const auto from = ground.clear({feet[0], top->feet, feet[2]});
			return std::hypot(from[0], from[1]) <= rules::kBeside / 2;
		}
	}
	return false;
}

namespace {

constexpr float kRise = 0.4f;  // ours: what is less is not a step up, as for isStep
constexpr float kSteepStep = 1.5f;  // a steep face lower than this is walked up (gameplay-ai.md, "On edges, steps and walls")
constexpr float kSteepRun = 12.0f;  // ours: how far ahead the top of a steep face is looked for
constexpr float kProbe = 0.5f;      // ours: the spacing of that look
constexpr float kBareEdge = 11.5f;  // floor with a bare edge gone onto (gameplay-ai.md, "On edges, steps and walls")
// What the teammate's step is a stall under: wanted faster than this a second, and less than this part of it, squared, left
// (gameplay-ai.md, "Finding the way").
constexpr float kStalls = 0.5f, kStalled = 0.0625f;

// Goes to a place, over the grid.
// A step aside, as the teammate takes out of where a wall holds it: toward a point 5 away in one of 8 ways, drawn, never the last.
void stepAside(State &state, Person &person) {
	Mind &mind = person.mind;
	auto way = static_cast<std::int8_t>(std::min(static_cast<int>(chance(state.random) * 8), 7));
	if (way == mind.sideways) {
		way = static_cast<std::int8_t>((way + 1) % 8);
	}
	const float angle = static_cast<float>(way) * std::numbers::pi_v<float> / 4;
	mind.sideways = way;
	mind.sidestep = rules::kSidestep;
	mind.goal = {person.position[0] + rules::kSidestepTo * std::sin(angle), person.position[2] + rules::kSidestepTo * std::cos(angle)};
	mind.going = true;
}

// The teammate's step: what a probe ahead leaves of it at a wall, slid down a face too steep to stand on as the player is, with
// friction on all. A frame that leaves under a quarter of a step wanted faster than 0.5 a second is a stall: a step aside, then a
// fresh way (gameplay-collision.md, "The teammate at walls"; gameplay-ai.md, "Finding the way"). Not tested while it steps
// aside (ours).
Vector walk(const Ground &ground, State &state, Person &person, const Vector &to, float far) {
	Mind &mind = person.mind;
	auto step = probeWall(ground, person.position, {to[0] - person.position[0], to[2] - person.position[2]});
	const auto on = ground.stand(person.position[0], person.position[2], person.position[1] + rules::kClimb);
	if (person.fall >= 0 && on && on->face && on->normal[1] < rules::kGround) {
		step = slideDown(person.slide, on->normal, step, 0);
	} else {
		person.slide = 0;
	}
	Vector next{person.position[0] + step[0], to[1], person.position[2] + step[1]};
	if (person.fall >= 0) {
		// Up to what go() found the step goes onto, as a plate with nothing under its edge up to 11.5 over the feet.
		const auto under = ground.stand(next[0], next[2], std::max(person.position[1] + rules::kClimb, to[1] + 0.01f));
		if (!under || under->feet < person.position[1] - rules::kClimb) {
			next[1] = person.position[1];
			person.fall = std::min(person.fall, -rules::kGravity * rules::kStep);
		} else {
			next[1] = under->feet;
		}
	}
	if (mind.sidestep > 0) {
		return next;
	}
	const float got = std::hypot(step[0], step[1]);
	if (mind.speed > kStalls && got * got < far * far * kStalled) {
		mind.stuck = 0;
		if (mind.tries < rules::kMostTries) {
			++mind.tries;
			stepAside(state, person);
		} else {
			mind.going = false;
		}
	} else if ((mind.stuck -= rules::kStep) < -rules::kStuckForgets) {
		mind.tries = 0;
	}
	return next;
}

// Goes to a place, over the grid. unsticks: as the teammate, steps aside and looks for a fresh way where a wall holds them.
void go(const Ground &ground, const formats::AiGrid &grid, const Doors &doors, State &state, std::size_t who, const Vector &aim, float speed,
		bool unsticks = false) {
	Person &person = state.people[who];
	Mind &mind = person.mind;
	mind.speed = speed;
	mind.plan = std::max(mind.plan - rules::kStep, 0.0f);
	const auto left = [&] { return std::hypot(mind.goal[0] - person.position[0], mind.goal[1] - person.position[2]); };
	if (mind.sidestep > 0) {
		mind.sidestep = std::max(mind.sidestep - rules::kStep, 0.0f);
		mind.plan = mind.sidestep > 0 ? std::max(mind.plan, rules::kStep) : 0;
	}
	// No way starts on an unwalked cell: walk straight back to the last walked one first
	// (gameplay-ai.md, "On edges, steps and walls").
	const auto onWalked = walkedAt(grid, person.position);
	if (onWalked.value_or(false)) {
		mind.walked = {person.position[0], person.position[2]};
		mind.hasWalked = true;
	}
	if (mind.plan <= 0 || (mind.going && left() < rules::kThere)) {
		mind.plan = rules::kPlans;
		mind.sidestep = 0;
		if (onWalked == false && mind.hasWalked) {
			mind.going = true;
			mind.goal = mind.walked;
		} else {
			const auto way = wayTo(grid, ground, person.position, aim);
			mind.going = way.has_value();
			mind.goal = way.value_or(std::array<float, 2>{});
		}
	}
	if (!mind.going || left() < 1e-3f || mind.opens != 0) {
		return;
	}
	if (meets(ground, doors, state, person)) {
		return;
	}
	const float far = std::min(speed * rules::kStep, left()), yaw = std::atan2(mind.goal[0] - person.position[0], mind.goal[1] - person.position[2]);
	Vector to{person.position[0] + far * std::sin(yaw), person.position[1], person.position[2] + far * std::cos(yaw)};
	auto support = ground.stand(to[0], to[2], person.position[1] + rules::kClimb);
	// Whether nothing rises from here toward a place as far as the body reaches, below a height: no riser, upright or leaning, only the
	// edge of a floor with nothing under it.
	const auto bare = [&](float top, float x, float z) {
		const float middle = (person.position[1] + top) / 2, apart = std::hypot(x - person.position[0], z - person.position[2]);
		if (apart < 1e-3f) {
			return false;
		}
		const float reach = (apart + rules::kBody) / apart;
		return ground.open({person.position[0], middle, person.position[2]}, {person.position[0] + (x - person.position[0]) * reach, middle, person.position[2] + (z - person.position[2]) * reach}) >= 1;
	};
	if (const auto higher = ground.stand(to[0], to[2], person.position[1] + kBareEdge);
		higher && higher->face && higher->feet > person.position[1] + rules::kClimb && bare(higher->feet, to[0], to[2])) {
		support = higher;
	}
	// Not up a face that holds nobody whose top, the first flatter face ahead, is over a low step; up steep faces that hold (O60);
	// off any drop. (gameplay-ai.md, "On edges, steps and walls")
	// Followed up the face itself, a probe at a time, so a floor overhead is not taken for its top.
	const auto ends = [&] {
		float last = support->feet;
		for (float ahead = far + kProbe; ahead < kSteepRun; ahead += kProbe) {
			const auto on = ground.stand(person.position[0] + ahead * std::sin(yaw), person.position[2] + ahead * std::cos(yaw), last + kProbe * 2);
			if (!on || on->feet < last - kProbe * 2) {
				return last;
			}
			last = on->feet;
			if (on->face && on->normal[1] >= rules::kGround) {
				return last;
			}
		}
		return last;
	};
	const bool leaning = support && !support->face && support->feet > person.position[1] + kRise && ground.under(to[0], to[2], support->feet) &&
						 !bare(support->feet, to[0], to[2]);
	const bool steep = !support || (leaning && ends() > person.position[1] + kSteepStep);
	if (steep) {
		mind.going = false;
		return;
	}
	// Down more than a step they fall, as the player does; the game's teammate walks off a drop of 5 to 40 and falls to the
	// ground below (gameplay-ai.md, "On edges, steps and walls").
	if (person.fall < 0 || support->feet < person.position[1] - rules::kClimb) {
		to[1] = person.position[1];
		person.fall = std::min(person.fall, -rules::kGravity * rules::kStep);
	} else {
		to[1] = support->feet;
	}
	if (unsticks) {
		to = walk(ground, state, person, to, far);
	} else {
		// No step goes deeper into a wall than a push of 4, nearer than 2.3 to it; the game's teammate came to 2.35 of one. Who stands
		// so far in, as between two walls, is not held where they are. What has a top within a step is not a wall but a step: the
		// game's teammate walks up to the riser of one 5 or 6 high and is on its top at once, and does not go up 7 (re/gameplay-ai.md,
		// "On edges, steps and walls"). Its upper edge pushes the lower sphere of the body from 5.5 up.
		const auto push = ground.clear(to), now = ground.clear(person.position);
		const float pushed = std::hypot(push[0], push[1]);
		const float before = std::hypot(now[0], now[1]);
		if (pushed <= rules::kBeside / 2) {
			mind.aside = 0;
		}
		// A push that grows along the way is not a wall across it but a face they come out of from behind, as from inside something
		// whose faces look out, which pushes nothing until they are past it: the game skips the back of a face (re/gameplay-collision.md),
		// and so they go on out of it. MOROCCO_CONVOY's teammate stopped so at 2934.5 -270 4806 (ours).
		const bool outOf = pushed > before && push[0] * (to[0] - person.position[0]) + push[1] * (to[2] - person.position[2]) > 0;
		// Nor is the edge of a floor with nothing under it, up to 11.5 over the feet: they go on under it until they are onto it, as above.
		const auto overhead = [&] {
			const float x = person.position[0] - push[0] / pushed * rules::kBody, z = person.position[2] - push[1] / pushed * rules::kBody;
			const auto top = ground.stand(x, z, person.position[1] + kBareEdge);
			return top && top->face && top->feet > person.position[1] + kRise && bare(top->feet, x, z);
		};
		const bool pressed = pushed > rules::kBeside / 2 && !outOf && !isStep(ground, to, {-push[0] / pushed, -push[1] / pushed}) && !overhead();
		if (pressed) {
			// They go on along the wall with the part of the step that is along it, as the game's teammate goes round the end of a slab
			// its way leads through, and step out of it to a push of 4, by no more than a step at a time, as the game's teammate steps out
			// of the foot of a steep rise it stands in (re/gameplay-ai.md, "On edges, steps and walls"). Met nearly head on, as a post the
			// grid's cells are wider than, they go along it by half a step to the side it pushes less on, the left where both are alike
			// (ours), as WATER_RIG_SP's teammate did not at -112.7 183 69. Round a corner the push may grow by a quarter of the step past 4,
			// no nearer than 2 to the wall (ours).
			const float out[2] = {push[0] / pushed, push[1] / pushed};
			const float way[2] = {to[0] - person.position[0], to[2] - person.position[2]};
			const float in = std::min(way[0] * out[0] + way[1] * out[1], 0.0f);
			std::array<float, 2> along{way[0] - in * out[0], way[1] - in * out[1]};
			// Once they have gone to one side, they keep to it while the wall pushes them, not back to where the way meets it again; but not
			// into another wall ahead that way, as at an inside corner, where the way leads out along this one. POLAND_MINE_SP's teammate
			// kept to its side into such a corner at 433 148.8 1185 and stood there until the player went on (ours).
			float kept = along[0] * -out[1] + along[1] * out[0];
			if (mind.aside != 0 && kept * mind.aside < 0 && std::hypot(along[0], along[1]) >= far / 4) {
				const auto ahead = ground.clear({person.position[0] - out[1] * mind.aside * far, person.position[1], person.position[2] + out[0] * mind.aside * far});
				if (std::hypot(ahead[0], ahead[1]) > std::max(before, rules::kBeside / 2 + far / 4)) {
					mind.aside = 0;
				}
			}
			if (std::hypot(along[0], along[1]) < far / 4 || (mind.aside != 0 && kept * mind.aside < 0)) {
				const auto pushes = [&](float side) {
					const auto there = ground.clear({person.position[0] - out[1] * side * far, person.position[1], person.position[2] + out[0] * side * far});
					return std::hypot(there[0], there[1]);
				};
				mind.aside = mind.aside != 0 ? mind.aside : pushes(-1) < pushes(1) ? -1.0f : 1.0f;
				along = {-out[1] * mind.aside * far / 2, out[0] * mind.aside * far / 2};
			}
			Vector slid{person.position[0] + along[0], person.position[1], person.position[2] + along[1]};
			auto still = ground.clear(slid);
			if (const float deep = std::hypot(still[0], still[1]); deep > rules::kBeside / 2) {
				const float back = std::min(deep - rules::kBeside / 2, far);
				slid = {slid[0] + still[0] / deep * back, slid[1], slid[2] + still[1] / deep * back};
				still = ground.clear(slid);
			}
			const auto under = ground.stand(slid[0], slid[2], person.position[1] + rules::kClimb);
			if (std::hypot(along[0], along[1]) < far / 4 || !under || std::abs(person.position[1] - under->feet) > rules::kClimb ||
				std::hypot(still[0], still[1]) > std::max(before, rules::kBeside / 2 + far / 4)) {
				mind.going = false;
				return;
			}
			to = {slid[0], under->feet, slid[2]};
		} else if (pushed > rules::kBeside / 2 && push[0] * (to[0] - person.position[0]) + push[1] * (to[2] - person.position[2]) <= 0) {
			// A step met along its side, on the way, is gone up, not pressed along: the game's teammate walking beside a riser 6 high
			// goes onto its top (re/gameplay-ai.md, "On edges, steps and walls"). They walk at its riser until over its top.
			Vector up{person.position[0] - push[0] / pushed * far, person.position[1], person.position[2] - push[1] / pushed * far};
			if (const auto under = ground.stand(up[0], up[2], person.position[1] + rules::kClimb); under && under->feet >= person.position[1]) {
				up[1] = under->feet;
				to = up;
			}
		}
	}
	turnTo(person, yaw);
	if (!taken(state, who, to)) {
		person.position = to;
		return;
	}
	// Round who stands there, to the one side or the other, as far as walls let them. To the same side when both go: they pass.
	for (const float aside : {-rules::kHalfTurn / 4, -rules::kHalfTurn / 2, rules::kHalfTurn / 4, rules::kHalfTurn / 2}) {
		Vector round{person.position[0] + far * std::sin(yaw + aside), person.position[1], person.position[2] + far * std::cos(yaw + aside)};
		const auto clear = ground.clear(round);
		const auto under = ground.stand(round[0], round[2], person.position[1] + rules::kClimb);
		if (clear[0] == 0 && clear[1] == 0 && under && std::abs(person.position[1] - under->feet) <= rules::kClimb) {
			round[1] = under->feet;
			if (!taken(state, who, round)) {
				person.position = round;
				return;
			}
		}
	}
	// Where walls leave no room on either side they squeeze past, but not past one who goes the same way ahead of them (ours).
	const auto walled = [&](float side) {
		const Vector beside{person.position[0] + side * std::cos(yaw), person.position[1], person.position[2] - side * std::sin(yaw)};
		const auto clear = ground.clear(beside);
		const auto under = ground.stand(beside[0], beside[2], person.position[1] + rules::kClimb);
		return clear[0] != 0 || clear[1] != 0 || !under || std::abs(person.position[1] - under->feet) > rules::kClimb;
	};
	const bool behind = std::ranges::any_of(state.people, [&](const Person &other) {
		return &other != &person && other.health > 0 && other.mind.going && between(other.position, to) < rules::kBeside && std::abs(apart(other.yaw, yaw)) < rules::kHalfTurn / 2;
	});
	if (walled(rules::kBeside) && walled(-rules::kBeside) && !behind) {
		person.position = to;
	}
}

// From place to place, and stands for a while at each. Who sees one to fight.
void fight(const Ground &ground, const formats::AiGrid &grid, const Doors &doors, const Foe &foe, State &state, std::size_t who) {
	Person &person = state.people[who];
	Mind &mind = person.mind;
	mind.stay = std::max(mind.stay - rules::kStep, 0.0f);
	mind.ask = std::max(mind.ask - rules::kStep, 0.0f);
	if (mind.placed) {
		const bool arrived = std::hypot(mind.place[0] - person.position[0], mind.place[1] - person.position[2]) < rules::kThere;
		if (!arrived && mind.stay > 0) {
			// As fast as that way is for who looks at their foe.
			const std::array<float, 2> &to = mind.going ? mind.goal : mind.place;
			const float off = apart(std::atan2(to[0] - person.position[0], to[1] - person.position[2]), person.yaw);
			go(ground, grid, doors, state, who, {mind.place[0], person.position[1], mind.place[1]}, off < rules::kHalfTurn / 4 ? rules::kFightAhead : rules::kFightOtherwise);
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
	const auto place = placeToFight(grid, person.position, foe.feet, state.random);
	mind.placed = place.has_value();
	mind.place = place.value_or(std::array<float, 2>{});
	mind.stay = place ? rules::kFightGivesUp : rules::kFightStand;
	mind.plan = 0;
}

// To and fro between the points of a route, and stands for a while at each.
void patrol(const Ground &ground, const formats::AiGrid &grid, const Doors &doors, const formats::Regions::Route &route, State &state, std::size_t who) {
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
	go(ground, grid, doors, state, who, {to[0], person.position[1], to[1]}, mind.bidSpeed > 0 ? mind.bidSpeed : rules::kTheirWalk);
}

void turn(Person &person) {
	Mind &mind = person.mind;
	if (mind.turning) {
		const float left = std::remainder(mind.heading - person.yaw, 2 * rules::kHalfTurn), most = rules::kTheirTurn * rules::kStep;
		mind.turning = std::abs(left) > most;
		person.yaw = std::remainder(person.yaw + std::clamp(left, -most, most), 2 * rules::kHalfTurn);
	}
}

// Where a script sends someone. False if it sends them nowhere.
bool sent(const Ground &ground, const formats::AiGrid &grid, const Doors &doors, State &state, std::size_t who) {
	Person &person = state.people[who];
	Mind &mind = person.mind;
	if (mind.bid != Bid::Going || person.health <= 0 || person.restrained || person.surrendered) {
		return false;
	}
	if (person.asleep || person.reels > 0) {
		mind.going = false;
		return true;
	}
	const float left = std::hypot(mind.bidTo[0] - person.position[0], mind.bidTo[1] - person.position[2]);
	if (left <= rules::kBidThere) {
		mind.bid = Bid::Arrived;
		mind.going = false;
		mind.plan = 0;
		return true;
	}
	if (left < formats::AiGrid::kCell) {
		mind.goal = mind.bidTo;
		mind.going = true;
		mind.plan = rules::kPlans;
	}
	go(ground, grid, doors, state, who, {mind.bidTo[0], person.position[1], mind.bidTo[1]}, mind.bidSpeed);
	if (!mind.going && mind.opens == 0) {
		mind.bid = Bid::NoWay;
	}
	person.stance = Stance::Standing;
	turn(person);
	return true;
}

// From a satchel that will go off, to where it can be got to.
void flee(const Ground &ground, const formats::AiGrid &grid, State &state, std::size_t who) {
	constexpr int kWays = 16;
	Person &person = state.people[who];
	const auto far = [&](const Satchel &one) { return std::hypot(person.position[0] - one.at[0], person.position[2] - one.at[2]); };
	const auto satchel = std::ranges::min_element(state.satchels, {}, far);
	if (satchel == state.satchels.end() || far(*satchel) >= rules::kFlees || satchel->left > rules::kSatchel - rules::kSatchelRuns) {
		return;
	}
	Mind &mind = person.mind;
	mind.fled = true;
	mind.plants = 0;
	mind.sent = false;
	const float away = std::atan2(person.position[0] - satchel->at[0], person.position[2] - satchel->at[2]);
	for (int i = 0; i < kWays && !mind.sent; ++i) {
		const float yaw = away + 2 * rules::kHalfTurn / kWays * static_cast<float>(i % 2 == 0 ? i / 2 : -(i + 1) / 2);
		const Vector to{satchel->at[0] + rules::kFlees * std::sin(yaw), person.position[1], satchel->at[2] + rules::kFlees * std::cos(yaw)};
		const auto support = ground.support(to[0], to[2], to[1] + rules::kClimb);
		if (support && wayTo(grid, ground, person.position, {to[0], support->feet, to[2]})) {
			mind.sent = mind.counted = true;
			mind.place = {to[0], to[2]};
			mind.up = support->feet;
			mind.plan = 0;
		}
	}
}

bool aims(const Person &person, const Foe &foe) { return apart(bearing(person.position, foe.feet), person.yaw) <= rules::kAims; }

// The teammate: stays near the player, and shoots at those who fight once one of them has hit either. In their mind placed is whether they
// follow, place where they go to, counted whether they ever have, stay how long the player has had another stance, and alarmed whether they
// have had to shoot back. theirs: the shots of enemies in this step, to which the teammate's are added.
// Whether the teammate sees one by the game's three rules: in its cone, in front and going, or behind and near (gameplay-ai.md,
// "Shooting"). Not whether anything is in the way.
bool inSight(const Person &mate, const Foe &foe, const rules::MateSight &sight) {
	const Vector eye = eyes(mate), to{foe.middle[0] - eye[0], foe.middle[1] - eye[1], foe.middle[2] - eye[2]};
	const float ahead = to[0] * std::sin(mate.yaw) + to[2] * std::cos(mate.yaw);
	const float far = std::hypot(to[0], to[1], to[2]);
	if (ahead > 0) {
		const float aside = std::sqrt(std::max(far * far - ahead * ahead, 0.0f));
		return aside <= rules::kConeEye + ahead * std::tan(sight.cone / 2) || foe.speed > rules::kSeenGoing;
	}
	return far < sight.behind;
}

// How far a shot passes from a place: from the nearest point of its line.
float passes(const Shot &shot, const Vector &at) {
	const Vector way{shot.to[0] - shot.from[0], shot.to[1] - shot.from[1], shot.to[2] - shot.from[2]};
	const float length = way[0] * way[0] + way[1] * way[1] + way[2] * way[2];
	const float part = length > 0 ? std::clamp(((at[0] - shot.from[0]) * way[0] + (at[1] - shot.from[1]) * way[1] + (at[2] - shot.from[2]) * way[2]) / length, 0.0f, 1.0f) : 0;
	return between(at, {shot.from[0] + way[0] * part, shot.from[1] + way[1] * part, shot.from[2] + way[2] * part});
}

// Where the teammate goes out from under fire: of the 8 ways along the grid, the one most toward the shooter, as far as 3 walked
// cells go on along it; where it stands if the first is not (gameplay-ai.md, "Under fire").
std::array<float, 2> refugeFrom(const formats::AiGrid &grid, const Vector &at, const Vector &threat) {
	const float tx = threat[0] - at[0], tz = threat[2] - at[2];
	int best = 0;
	float most = -1e9f;
	for (int way = 0; way < 8; ++way) {
		const float angle = static_cast<float>(way) * std::numbers::pi_v<float> / 4;
		const float dx = std::round(std::sin(angle)), dz = std::round(std::cos(angle));
		const float along = (tx * dx + tz * dz) / std::hypot(dx, dz);
		if (along > most) {
			most = along;
			best = way;
		}
	}
	const float angle = static_cast<float>(best) * std::numbers::pi_v<float> / 4;
	const float dx = std::round(std::sin(angle)) * formats::AiGrid::kCell, dz = std::round(std::cos(angle)) * formats::AiGrid::kCell;
	std::array<float, 2> to{at[0], at[2]};
	for (int cell = 1; cell <= rules::kRefugeCells; ++cell) {
		const Vector next{at[0] + dx * static_cast<float>(cell), at[1], at[2] + dz * static_cast<float>(cell)};
		if (!walkedAt(grid, next).value_or(false)) {
			break;
		}
		to = {next[0], next[2]};
	}
	return to;
}

void accompany(const Ground &ground, const formats::AiGrid &grid, const Doors &doors, const Arsenal &arsenal, State &state, std::size_t who, std::vector<Shot> &theirs,
			   bool underFire, const rules::MateSight &sight) {
	Person &mate = state.people[who];
	Mind &mind = mate.mind;
	const Player &player = state.player;
	if (mate.health <= 0) {
		return;
	}
	// Getting up, at a door, or filling a magazine.
	if (mate.flinch != Clip::None && mate.reels > 0) {
		mind.going = false;
		return;
	}
	mind.wait = std::max(mind.wait - rules::kStep, 0.0f);
	const auto forMate = static_cast<std::uint32_t>(who) + 2;
	if (underFire) {
		// Not while it fights already, as the game's task of fighting is not interrupted (ours: alarmed stands for it).
		const bool fights = mind.alarmed;
		mind.fire *= std::pow(rules::kFireFades, rules::kStep);
		std::optional<Vector> threat;
		for (const Shot &shot : theirs) {
			if (shot.by < state.people.size() && shot.by != who && (state.people[shot.by].side & kEnemy) != 0) {
				const float d = passes(shot, over(mate.position, rules::kTheirMuzzle));
				if (d < rules::kNearShot) {
					mind.fire += rules::kNearShotAdds * (1 - d / rules::kNearShot);
					threat = state.people[shot.by].position;
				}
			}
		}
		if (mind.pinned <= 0 && !fights && threat && mind.fire > rules::kUnderFire) {
			mind.pinned = rules::kPinnedFor;
			mind.refuge = refugeFrom(grid, mate.position, *threat);
			mind.plan = 0;
			// It drops what it was ordered to use: that use's script ends.
			std::erase_if(state.scripts.threads, [&](const script::Thread &one) { return one.who == forMate; });
		}
	}
	for (const Shot &shot : theirs) {
		if (shot.who == kThePlayer || shot.who == who) {
			mind.wait = mind.alarmed ? mind.wait : rules::kAnswers;
			mind.alarmed = true;
			mind.unseen = 0;
		}
	}
	std::optional<Foe> foe;
	const Arsenal::Body *body = bodyOf(arsenal, mate);
	for (std::size_t i = 0; (mind.alarmed || mind.freely) && body != nullptr && body->gun && i < state.people.size(); ++i) {
		const Person &other = state.people[i];
		// Told to fire at will, at those too who have noticed nobody.
		if (i == who || !acts(arsenal, other) || (!other.mind.alarmed && !mind.freely)) {
			continue;
		}
		const Foe one = asFoe(state, i);
		const float away = between(mate.position, one.feet);
		// Once alarmed it turns to whoever is nearest in the open, as the game's turned 150 degrees to answer a hit (ours: what
		// lets it is not traced).
		if (!mind.alarmed && !inSight(mate, one, sight)) {
			continue;
		}
		if (away <= std::min(body->gun->farthest, rules::kFight) && (!foe || away < between(mate.position, foe->feet)) && ground.open(eyes(mate), one.middle) >= 1 && !throughSmoke(state, eyes(mate), one.middle)) {
			foe = one;
			foe->hits = rules::kMateHits;
		}
	}
	if (mind.pinned > 0) {
		foe.reset();
	}
	if (foe && !mind.alarmed) {
		mind.alarmed = true;
		mind.wait = rules::kMateAims;
	}
	mind.unseen = foe || !mind.alarmed ? 0 : mind.unseen + rules::kStep;
	if (mind.unseen >= rules::kForgets) {
		mind.alarmed = false;
		mind.burst = 0;
	}

	const float s = std::sin(player.yaw), c = std::cos(player.yaw), speed = std::hypot(player.velocity[0], player.velocity[1]);
	const bool goes = speed > rules::kLoudSpeed;
	// At what it was ordered to use until that use's script, which runs for it, ends (missions-ftb1.md, Scripts).
	const bool uses = std::ranges::any_of(state.scripts.threads, [&](const script::Thread &one) { return one.who == forMate && one.run != 0; });
	const float away = std::hypot(player.position[0] - mate.position[0], player.position[2] - mate.position[2]);
	if (state.satchels.empty()) {
		mind.fled = false;
	} else if (!mind.fled) {
		flee(ground, grid, state, who);
	}
	if (goes && !mind.sent && mind.plants == 0 && !uses && !mind.fled) {
		// Behind them and to their right, and ahead by how they go.
		const float ahead = -player.velocity[1] * rules::kMateAhead - rules::kMateBehind, right = player.velocity[0] * rules::kMateAhead + rules::kMateAside;
		mind.place = {player.position[0] + ahead * s - right * c, player.position[2] + ahead * c + right * s};
	}
	if (!foe && mind.pinned <= 0 && !mind.stays && !mind.sent && mind.plants == 0 && !uses && !mind.fled && away > rules::kLeash) {
		const float ahead = -player.velocity[1], right = player.velocity[0];
		const float x = player.position[0] - (ahead * s - right * c) * rules::kLeashBack, z = player.position[2] - (ahead * c + right * s) * rules::kLeashBack;
		const auto under = ground.stand(x, z, player.position[1] + rules::kClimb);
		mate.position = {x, under ? under->feet : player.position[1], z};
		mate.fall = 0;
		mind.going = mind.placed = false;
		mind.plan = 0;
		mind.stuck = mind.sidestep = 0;
		mind.tries = 0;
		mind.hasWalked = false;
	} else if (mind.stays) {
		mind.placed = false;
	} else if (!mind.placed && goes && away > (mind.counted ? rules::kMateFollows : rules::kMateBegins)) {
		mind.placed = mind.counted = true;
		mind.plan = 0;
	}
	if (mind.pinned > 0) {
		mind.pinned -= rules::kStep;
		if (mind.pinned <= 0 || mind.fire <= rules::kUnderFireEnds) {
			mind.pinned = 0;
			mind.fire = 0;
			mind.going = mind.placed = false;
		} else if (std::hypot(mind.refuge[0] - mate.position[0], mind.refuge[1] - mate.position[2]) >= rules::kThere) {
			go(ground, grid, doors, state, who, {mind.refuge[0], mate.position[1], mind.refuge[1]}, rules::kPinnedSpeed, true);
		} else {
			mind.going = false;
		}
	} else if (foe) {
		mind.going = false;
		turnTo(mate, bearing(mate.position, foe->feet));
	} else if (mind.sent) {
		const Vector to{mind.place[0], mind.up, mind.place[1]};
		if (std::hypot(to[0] - mate.position[0], to[2] - mate.position[2]) < rules::kSentThere) {
			mind.sent = mind.going = false;
		} else {
			go(ground, grid, doors, state, who, to, rules::kSentRuns, true);
			// Nobody can get there, when the way has just been looked for; or no nearer, where the last cell of it ends.
			const bool end = std::hypot(to[0] - mate.position[0], to[2] - mate.position[2]) < rules::kSentNear && std::hypot(mind.goal[0] - mate.position[0], mind.goal[1] - mate.position[2]) < rules::kThere;
			mind.sent = !end && (mind.going || mind.plan < rules::kPlans);
		}
	} else if (mind.plants != 0) {
		mind.going = false;
		const Vector at{mind.place[0], mind.up, mind.place[1]};
		turnTo(mate, bearing(mate.position, at));
		mind.planting -= rules::kStep;
		if (std::hypot(at[0] - mate.position[0], at[2] - mate.position[2]) > rules::kMatePlantsFrom) {
			mind.plants = 0;  // nobody gets there
		} else if (mind.planting <= 0) {
			if (state.satchels.size() < kMostSatchels) {
				state.satchels.push_back({mind.plants, at, rules::kSatchel});
			}
			mind.plants = 0;
		}
	} else if (mind.fled) {
		mind.going = false;
	} else if (uses) {
		mind.going = mind.placed = false;
	} else if (mind.placed) {
		const float left = std::hypot(mind.place[0] - mate.position[0], mind.place[1] - mate.position[2]);
		if (left < rules::kMateThere) {
			mind.placed = mind.going = false;
		} else {
			const float fast = left <= rules::kMateWalks ? std::clamp(rules::kMateFaster * speed, rules::kSpeeds[0].forward / 4, rules::kMateRuns) : rules::kMateRuns;
			go(ground, grid, doors, state, who, {mind.place[0], player.position[1], mind.place[1]}, fast, true);
			// Where nobody can get to, as behind a wall: to the player then, when the way has just been looked for.
			if (!mind.going && mind.plan >= rules::kPlans && away > rules::kMateFollows) {
				mind.plan = 0;
				go(ground, grid, doors, state, who, player.position, away > rules::kMateWalks ? rules::kMateRuns : std::max(fast, rules::kMateRuns / 2), true);
			} else if (!mind.going && away <= rules::kMateFollows) {
				mind.placed = false;
			}
		}
	} else {
		mind.going = false;
	}
	if (mind.going) {
		mate.stance = Stance::Standing;
		mind.stay = 0;
	} else if (mate.stance != player.stance) {
		mind.stay += rules::kStep;
		if (mind.stay >= rules::kMateStance) {
			mate.stance = player.stance;
			mind.stay = 0;
		}
	} else {
		mind.stay = 0;
	}
	turn(mate);
	// Within reach they strike, and who is struck is thrown, unhurt.
	if (foe && between(mate.position, foe->feet) <= rules::kTheirReach) {
		if (mind.wait <= 0 && aims(mate, *foe)) {
			Person &other = state.people[foe->who];
			throwBack(other, mate.position);
			other.reels = std::max(other.reels, rules::kStruck);
			other.flinch = Clip::None;
			other.flinched = 0;
			other.mind.alarmed = true;
			mind.wait = rules::kTheirBlows - rules::kTheirBlow;
			mind.burst = 0;
			mate.flinch = kTheirBlowClip;
			mate.flinched = 0;
			mate.reels = rules::kTheirBlow;
		}
		return;
	}
	if (foe && mind.wait <= 0 && aims(mate, *foe) && theirs.size() + state.shots.size() < kMostShots) {
		shoot(ground, arsenal, state, mate, *body->gun, *foe, theirs, false);
		reload(arsenal, mate, *body->gun);
	}
}

}  // namespace

bool allied(const Arsenal &arsenal, const Person &person) {
	const Arsenal::Body *body = bodyOf(arsenal, person);
	return body != nullptr && body->hostile && person.group != kNoGroup && (person.side & (kFriend | kEnemy)) == kFriend;
}

void settle(const Arsenal &arsenal, State &state) {
	for (Person &person : state.people) {
		const Arsenal::Body *body = bodyOf(arsenal, person);
		if (body != nullptr && !body->hostile && person.group != kNoGroup && (person.side & kFriend) != 0) {
			person.side |= kEnemy;
		}
	}
}

std::optional<Thrown> deploy(const Ground &ground, const Arsenal &arsenal, State &state, std::uint32_t mate, std::size_t which) {
	constexpr float kAhead = 300;
	const auto who = mate == 0 ? state.people.end() : std::ranges::find(state.people, mate, &Person::name);
	const auto found = who == state.people.end() ? arsenal.bodies.end() : arsenal.bodies.find(who->type);
	const Arsenal::Body *body = found == arsenal.bodies.end() ? nullptr : &found->second;
	if (body == nullptr || who->health <= 0 || who->restrained || which >= body->throws.size() || (who->deployed >> which & 1) != 0) {
		return std::nullopt;
	}
	const Player &player = state.player;
	const auto aimed = aimedAt(ground, player, kAhead);
	const Vector eye = eyeOf(player, eyeHeight(player));
	const Vector to = aimed ? aimed->at : Vector{eye[0] + std::sin(player.yaw) * kAhead, eye[1], eye[2] + std::cos(player.yaw) * kAhead};
	const auto one = throwFrom(arsenal, state, *who, body->throws[which], to);
	if (one) {
		who->deployed = static_cast<std::uint8_t>(who->deployed | 1u << which);
	}
	return one;
}

void tell(const Ground &ground, State &state, std::uint32_t mate, Order order, std::uint32_t place) {
	const auto who = mate == 0 ? state.people.end() : std::ranges::find(state.people, mate, &Person::name);
	if (who == state.people.end() || who->health <= 0) {
		return;
	}
	Mind &mind = who->mind;
	// docs/re/gameplay-stats.md: each order to the team counts; one that has nothing to be about is none, which is ours.
	const auto counted = [&] { state.tally.commands = static_cast<std::uint16_t>(std::min<int>(state.tally.commands + 1, UINT16_MAX)); };
	if (order != Order::MoveTo && order != Order::Plant && order != Order::Cover) {
		counted();
	}
	switch (order) {
	case Order::FireAtWill: mind.freely = true; break;
	case Order::HoldFire:
		mind.freely = mind.alarmed = false;
		mind.burst = 0;
		break;
	case Order::Follow:
		// Comes back at once, however near.
		mind.stays = mind.sent = false;
		mind.plants = 0;
		mind.counted = mind.placed = true;
		mind.place = {state.player.position[0], state.player.position[2]};
		mind.plan = 0;
		break;
	case Order::HoldPosition:
		mind.stays = true;
		mind.sent = false;
		mind.plants = 0;
		break;
	case Order::MoveTo:
	case Order::Plant:
	case Order::Cover: {
		const auto aimed = aimedAt(ground, state.player, rules::kSentFarthest);
		if (!aimed) {
			return;
		}
		if (order == Order::Plant && (place == 0 || std::ranges::contains(state.satchels, place, &Satchel::node))) {
			return;
		}
		counted();
		// Goes on following after planting, if that was so.
		mind.stays = mind.stays || order != Order::Plant;
		mind.sent = false;
		mind.plants = 0;
		if (order == Order::Cover) {
			turnTo(*who, bearing(who->position, aimed->at));
			return;
		}
		// Before what it is on, and on the ground there.
		const Vector eye = eyeOf(state.player, eyeHeight(state.player));
		const float part = std::max(between(eye, aimed->at) - rules::kSentBefore, 0.0f) / std::max(between(eye, aimed->at), rules::kSentBefore);
		const Vector at{eye[0] + (aimed->at[0] - eye[0]) * part, eye[1] + (aimed->at[1] - eye[1]) * part, eye[2] + (aimed->at[2] - eye[2]) * part};
		const auto support = ground.support(at[0], at[2], std::max(at[1], aimed->at[1]));
		if (support) {
			mind.sent = mind.counted = true;
			mind.place = {at[0], at[2]};
			mind.up = support->feet;
			mind.plan = 0;
			mind.plants = order == Order::Plant ? place : 0;
			mind.planting = rules::kMatePlants;
		}
		break;
	}
	}
}

float noticingTime(float distance) { return line(distance, 45, 120, 0.05f, 0.5f); }

float aimingTime(float distance) { return line(distance, 45, 90, 0.15f, 1.5f); }

void think(const Ground &ground, const formats::AiGrid &grid, const Arsenal &arsenal, State &state, std::span<const formats::Regions::Route> routes, std::uint32_t mateName, std::span<const std::uint32_t> shut,
		   const rules::Waking &waking, bool underFire, const rules::MateSight &sight) {
	const auto named = mateName == 0 ? state.people.end() : std::ranges::find(state.people, mateName, &Person::name);
	const auto mate = static_cast<std::size_t>(named - state.people.begin());
	wake(arsenal, waking, state);
	fallen(ground, arsenal, state);
	drop(ground, state);
	std::vector<Shot> shots;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		if (i == mate) {
			// Who accompanies the player is not sent.
			Bid &bid = state.people[i].mind.bid;
			bid = bid == Bid::Going ? Bid::NoWay : bid;
			continue;
		}
		if (sent(ground, grid, shut, state, i)) {
			continue;
		}
		Person &person = state.people[i];
		Mind &mind = person.mind;
		// docs/re/gameplay-script.md: SIGNAL 2. They finish turning where they were turned to; whether they notice meanwhile is ours: they do not.
		if (mind.held) {
			mind.going = false;
			turn(person);
			continue;
		}
		const bool against = acts(arsenal, person);
		// Who has been hit does nothing for a while.
		if (person.reels > 0 || (person.act != 0 && mind.alarmed) || (!against && !helps(arsenal, person))) {
			mind.going = false;
			if (person.reels <= 0 && !mind.alarmed && !person.asleep && person.health > 0 && !person.restrained && !person.surrendered) {
				turn(person);
			}
			continue;
		}
		const std::optional<Foe> foe = seen(ground, arsenal, state, person, mate);
		const bool sees = foe.has_value();
		const float away = between(person.position, sees ? foe->feet : state.player.position);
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
		} else if (mind.alarmed && (mind.unseen >= rules::kForgets || (against && state.player.health <= 0))) {
			mind.alarmed = mind.going = mind.placed = false;
			mind.burst = 0;
			mind.unseen = 0;
		}
		if (against && !mind.alarmed && state.player.health > 0) {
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
		const bool within = against && sees && (foe->who == kThePlayer || foe->who == mate) && mind.alarmed && away <= rules::kTheirReach;
		if (within) {
			// They strike there, and do not shoot.
			mind.going = mind.placed = false;
			turnTo(person, bearing(person.position, foe->feet));
			if (mind.wait <= 0 && aims(person, *foe)) {
				strike(state, person, foe->who);
			}
		} else if (mind.alarmed) {
			// Who does not see the player goes to them.
			if (gun && sees) {
				fight(ground, grid, shut, *foe, state, i);
			} else if (against && gun && away > rules::kNearEnough) {
				mind.placed = false;
				mind.stay = 0;
				go(ground, grid, shut, state, i, state.player.position, rules::kTheirRun);
			} else {
				mind.going = false;
			}
			if (sees && (!mind.going || mind.placed)) {
				turnTo(person, bearing(person.position, foe->feet));
			}
		}
		if (!mind.alarmed && mind.route < routes.size() && mind.startled <= 0 && mind.watched <= 0 && person.act == 0) {
			patrol(ground, grid, shut, routes[mind.route], state, i);
		} else if (!mind.alarmed) {
			mind.going = false;
		}
		// They fight crouching, and run upright.
		if (mind.going || !mind.alarmed) {
			person.stance = Stance::Standing;
		} else if (sees && gun) {
			person.stance = Stance::Crouching;
		}
		turn(person);
		if (mind.alarmed && sees && !within && (!mind.going || mind.placed) && gun && mind.wait <= 0 && aims(person, *foe) && shots.size() + state.shots.size() < kMostShots && (!against || state.player.health > 0)) {
			shoot(ground, arsenal, state, person, *gun, *foe, shots, foe->who != kThePlayer && foe->who != mate);
			reload(arsenal, person, *gun);
		}
	}
	if (mate < state.people.size()) {
		accompany(ground, grid, shut, arsenal, state, mate, shots, underFire, sight);
	}
	rest(ground, state);
	state.shots.insert(state.shots.end(), shots.begin(), shots.end());
	hear(arsenal, waking, state);
}

}  // namespace socom::sim
