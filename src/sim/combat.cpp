#include "sim/combat.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <type_traits>
#include <utility>

#include "sim/rules.h"

namespace socom::sim {

namespace {

constexpr float kDegree = rules::kHalfTurn / 180;

std::size_t of(Stance stance) { return static_cast<std::size_t>(stance); }

Vector plus(const Vector &a, const Vector &b, float times) { return {a[0] + b[0] * times, a[1] + b[1] * times, a[2] + b[2] * times}; }
Vector minus(const Vector &a, const Vector &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
float dot(const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float length(const Vector &a) { return std::sqrt(dot(a, a)); }
Vector scaled(const Vector &a, float to) { return {a[0] * to, a[1] * to, a[2] * to}; }
Vector cross(const Vector &a, const Vector &b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }

// Where a line meets an upright cylinder, as a part of the line, if it does. A line that begins inside meets it at once.
std::optional<float> meets(const Vector &from, const Vector &way, const Vector &feet, const rules::Shape &shape) {
	const float x = from[0] - feet[0], z = from[2] - feet[2];
	const float a = way[0] * way[0] + way[2] * way[2], b = x * way[0] + z * way[2], c = x * x + z * z - shape.radius * shape.radius;
	float first = 0, last = 1;
	if (a < 1e-9f) {
		if (c > 0) {
			return std::nullopt;
		}
	} else {
		const float root = b * b - a * c;
		if (root < 0) {
			return std::nullopt;
		}
		first = std::max(first, (-b - std::sqrt(root)) / a);
		last = std::min(last, (-b + std::sqrt(root)) / a);
	}
	const float low = feet[1] + shape.low - from[1], high = feet[1] + shape.high - from[1];
	if (std::abs(way[1]) < 1e-9f) {
		if (low > 0 || high < 0) {
			return std::nullopt;
		}
	} else {
		first = std::max(first, std::min(low / way[1], high / way[1]));
		last = std::min(last, std::max(low / way[1], high / way[1]));
	}
	return first <= last ? std::optional(first) : std::nullopt;
}

// Whether someone can be hit or locked on to. In the game those who sleep are not there at all. What wakes others than enemies is
// not known.
bool there(const Arsenal &arsenal, const Player &player, const Person &person) {
	return person.health > 0 && (!person.asleep || (!hostile(arsenal, person) && length(minus(person.position, player.position)) <= rules::kAwake));
}

struct Met {
	float part = 1;  // of the line
	std::uint32_t who = kNobody;
	std::size_t where = 0;  // part of the body
};

// What a line meets first, of the ground and of those who can be hit.
Met firstOn(const Ground &ground, const Arsenal &arsenal, const State &state, const Vector &from, const Vector &to) {
	Met out{ground.open(from, to), kNobody, 0};
	const Vector way = minus(to, from);
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const Person &person = state.people[i];
		if (!there(arsenal, state.player, person)) {
			continue;
		}
		for (const rules::Shape &shape : rules::kShapes[of(person.stance)]) {
			const Vector feet{person.position[0] + shape.ahead * std::sin(person.yaw), person.position[1], person.position[2] + shape.ahead * std::cos(person.yaw)};
			const auto at = meets(from, way, feet, shape);
			if (at && *at < out.part) {
				out = {*at, static_cast<std::uint32_t>(i), shape.part};
			}
		}
	}
	return out;
}

Vector facingOf(const Player &player) {
	const float up = pitchOf(player);
	return {std::sin(player.yaw) * std::cos(up), std::sin(up), std::cos(player.yaw) * std::cos(up)};
}

// The camera's line of sight, from beside the player's head so that nothing behind them stops it (ours), and what it meets
// first; through a scope it is from the eye.
struct Sight {
	Vector from, to;
	Met met;
};

Sight sightOf(const Ground &ground, const Rules &r, const Arsenal &arsenal, const State &state) {
	const Player &player = state.player;
	const Vector facing = facingOf(player);
	const Vector from = plus(viewOf(r, player, eyeHeight(player)), facing, eyeBack(player));
	const Vector to = plus(from, facing, rules::kSentFarthest);
	return {from, to, firstOn(ground, arsenal, state, from, to)};
}

std::optional<std::uint32_t> whom(const Ground &ground, const Rules &r, const Arsenal &arsenal, const State &state) {
	const Met met = sightOf(ground, r, arsenal, state).met;
	return met.who == kNobody ? std::nullopt : std::optional(met.who);
}

Vector chestOf(const Person &person) { return {person.position[0], person.position[1] + rules::kMiddles[of(person.stance)], person.position[2]}; }

const Arsenal::Body *bodyOf(const Arsenal &arsenal, const Person &person) {
	const auto found = arsenal.bodies.find(person.type);
	return found == arsenal.bodies.end() ? nullptr : &found->second;
}

// How far the way to someone is from where the player faces.
float offAxis(const Player &player, const Person &person) {
	const float bearing = std::atan2(person.position[0] - player.position[0], person.position[2] - player.position[2]);
	return std::abs(std::remainder(bearing - player.yaw, 2 * rules::kHalfTurn));
}

bool canBeLocked(const Ground &ground, const Rules &r, const Arsenal &arsenal, const Player &player, const Person &person) {
	if (!hostile(arsenal, person) || person.restrained || person.surrendered || !there(arsenal, player, person)) {
		return false;
	}
	const Vector eye = viewOf(r, player, eyeHeight(player)), chest = chestOf(person);
	if (length(minus(chest, eye)) > weaponOf(arsenal, player)->lock) {
		return false;
	}
	const Vector head{player.position[0], player.position[1] + eyeHeight(player), player.position[2]};
	return ground.open(head, chest) >= 1;
}

void lock(const Ground &ground, const Rules &r, const Arsenal &arsenal, State &state, const Input &input) {
	Player &player = state.player;
	// Through a scope the same button aims steadily.
	player.lockRate = 0;
	if (!input.lock || zoomed(player) || state.assist == Assist::Off) {
		player.lockedOn = kNobody;
		return;
	}
	const auto assist = static_cast<std::size_t>(state.assist);
	if (player.lockedOn < state.people.size() && !canBeLocked(ground, r, arsenal, player, state.people[player.lockedOn])) {
		player.lockedOn = kNobody;
	}
	if (player.lockedOn >= state.people.size()) {
		player.lockedOn = kNobody;
		float best = rules::kLockAngle[assist];
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			const float off = offAxis(player, state.people[i]);
			if (off < best && canBeLocked(ground, r, arsenal, player, state.people[i])) {
				best = off;
				player.lockedOn = static_cast<std::uint32_t>(i);
			}
		}
		player.lockTurn = rules::kLockTurn[assist];
	}
	if (player.lockedOn == kNobody) {
		return;
	}
	// So that the reticle, which is to the right, is on them.
	const Vector to = minus(chestOf(state.people[player.lockedOn]), player.position);
	const float away = std::max(std::hypot(to[0], to[2]), rules::kEyeRight);
	const float wanted = std::atan2(to[0], to[2]) + std::asin(rules::kEyeRight / away);
	const float part = std::min(rules::kStep / std::max(player.lockTurn, rules::kStep), 1.0f);
	player.lockTurn = std::max(player.lockTurn - rules::kStep, 0.0f);
	const float turn = std::remainder(wanted - player.yaw, 2 * rules::kHalfTurn) * part;
	player.yaw += turn;
	player.lockRate = std::abs(turn) / rules::kStep;
	player.yaw -= 2 * rules::kHalfTurn * std::floor(player.yaw / (2 * rules::kHalfTurn));
}

// Where the player's shot starts: in the middle of the body at a height by stance, ahead of the feet; through a scope, the eye.
Vector shotFrom(const Rules &r, const Player &player) {
	if (player.scope > 0) {
		return viewOf(r, player, eyeHeight(player));
	}
	const Stance stance = player.acting == Act::Mine ? Stance::Crouching : player.change > 0 ? player.next : player.stance;
	const rules::ShotStart &start = r.shotStarts[of(stance)];
	return {player.position[0] + std::sin(player.yaw) * start.ahead, player.position[1] + start.up, player.position[2] + std::cos(player.yaw) * start.ahead};
}

void shoot(const Ground &ground, const Rules &r, const Scatter &scatter, const Arsenal &arsenal, State &state) {
	Player &player = state.player;
	const formats::Firearm &weapon = *weaponOf(arsenal, player);
	const Vector facing = facingOf(player);
	// gameplay-camera.md, "Sight and shots, both games": from the body at where the camera's line of sight meets the world, or
	// along that line to its end; through a scope along the view.
	const Vector from = shotFrom(r, player);
	Vector way = facing;
	if (player.scope == 0) {
		const Sight sight = sightOf(ground, r, arsenal, state);
		const Vector to = minus(plus(sight.from, minus(sight.to, sight.from), sight.met.part), from);
		// What the sight meets behind the muzzle, someone between it and the camera, is not aimed at (ours).
		way = dot(to, facing) > 1e-3f ? scaled(to, 1 / length(to)) : facing;
	}
	if (player.lockedOn < state.people.size()) {
		const Vector to = minus(chestOf(state.people[player.lockedOn]), from);
		way = length(to) > 1e-3f ? scaled(to, 1 / length(to)) : facing;
	}

	const std::array<float, 2> aside = scatter.aside(weapon, player.stance, player.gun, state.random);
	Vector right = cross(way, {0, 1, 0});
	right = length(right) > 1e-3f ? scaled(right, 1 / length(right)) : Vector{1, 0, 0};
	const Vector up = cross(right, way);
	way = plus(plus(way, right, aside[0]), up, aside[1]);
	way = scaled(way, 1 / length(way));

	if (const Arsenal::Grenade &round = arsenal.rounds[player.second ? 1 : 0]; round.speed > 0) {
		if (state.thrown.size() < kMostThrown) {
			Thrown one;
			one.sort = static_cast<std::uint8_t>(kFired + (player.second ? 1 : 0));
			one.position = from;
			one.velocity = scaled(way, round.speed);
			one.left = rules::kRoundFlies;
			state.thrown.push_back(one);
		}
		// Heard and seen where it leaves.
		state.shots.push_back({from, plus(from, way, 1), kNobody, kThePlayer});
	} else {
		const Vector end = plus(from, way, weapon.farthest);
		const Met met = firstOn(ground, arsenal, state, from, end);
		const Vector hit = plus(from, minus(end, from), met.part);
		if (met.who != kNobody) {
			Person &person = state.people[met.who];
			const float points = pointsAt(arsenal, player, met.part * weapon.farthest);
			if (const Arsenal::Body *body = bodyOf(arsenal, person); body != nullptr && points >= rules::kLeastHarm) {
				hurt(*body, person, met.where, points);
				flinch(arsenal, person, met.where, state.random);
			}
		}
		state.shots.push_back({from, hit, met.who, kThePlayer});
	}

	scatter.kick(weapon, player.stance, player.gun);
	const formats::Firearm::Cone &cone = weapon.cones[of(player.stance)];
	if (zoomed(player)) {
		player.climbing += (cone.climb + cone.climbMore * chance(state.random)) * kDegree;
	}
}

// What one looks through, and what shots have done to the view.
void look(const Arsenal &arsenal, Player &player, const Input &raw, bool open) {
	const std::uint8_t held = static_cast<std::uint8_t>((raw.zoomIn ? 1 : 0) | (raw.zoomOut ? 2 : 0));
	const auto left = static_cast<std::uint8_t>(player.heldScope & ~held);
	player.heldScope = held;
	const bool gun = player.hands == Hands::First || player.hands == Hands::Second;
	const std::vector<float> &times = player.second ? arsenal.secondScope : arsenal.scope;
	const std::size_t most = gun ? std::min<std::size_t>(times.size(), kMostScope - 1) + 1 : 1;
	const bool before = zoomed(player);
	// As often as it is let go of.
	if (!open && (left & 1) != 0 && player.scope < most) {
		++player.scope;
	}
	if (!open && (left & 2) != 0 && player.scope > 0) {
		--player.scope;
	}
	if (player.binoculars || player.health <= 0 || player.acting != Act::None || player.scope > most || (zoomed(player) && player.swap > 0)) {
		player.scope = 0;
	}
	player.nearer = player.scope == 0 ? 0 : player.scope == 1 ? rules::kFirstStep : times[player.scope - 2u];
	if (!zoomed(player)) {
		player.climb = player.climbing = 0;
		if (before && !raw.twoSticks) {
			player.pitch = rules::kPitchRest;
		}
		return;
	}
	const formats::Firearm::Cone &cone = weaponOf(arsenal, player)->cones[of(player.stance)];
	const float up = std::min(player.climbing, cone.rises * kDegree * rules::kStep);
	player.climb += up;
	player.climbing -= up;
	if (up <= 0) {
		player.climb = std::max(player.climb - cone.falls * kDegree * rules::kStep, 0.0f);
		player.climbing = 0;
	}
}

void load(Player &player, const formats::Firearm &weapon) {
	Gun &gun = player.gun;
	const auto more = static_cast<std::uint16_t>(std::min<int>(weapon.rounds - std::min(gun.rounds, weapon.rounds), gun.reserve));
	gun.rounds = static_cast<std::uint16_t>(gun.rounds + more);
	gun.reserve = static_cast<std::uint16_t>(gun.reserve - more);
	gun.reload = player.second ? rules::kReloadSecond : rules::kReload[of(player.stance)];
	gun.burst = 0;
}

// The mode that a weapon starts in: bursts of the rifle's two.
std::uint8_t firstMode(std::uint8_t modes) {
	for (const std::uint8_t mode : {formats::kAutomatic, formats::kBurst}) {
		if ((modes & mode) != 0) {
			return mode;
		}
	}
	return formats::kSingle;
}

// The one after another: those that are lower, then the first again. With three the order is ours.
std::uint8_t modeAfter(std::uint8_t modes, std::uint8_t now) {
	for (int lower = now >> 1; lower > 0; lower >>= 1) {
		if ((modes & lower & (formats::kSingle | formats::kBurst | formats::kAutomatic)) != 0) {
			return static_cast<std::uint8_t>(lower);
		}
	}
	return firstMode(modes);
}

// How far aside the one stick of a PSP is for someone who stands still and turns as fast: 0 to 1. So looking with two opens
// the cone as much, which is ours.
float asStick(const Rules &r, Stance stance, float rate) {
	float low = 0, high = 1;
	for (int i = 0; i < 12; ++i) {
		const float middle = (low + high) / 2;
		(std::abs(turnRate(r, stance, middle, 0)) < std::abs(rate) ? low : high) = middle;
	}
	return high;
}

// What opens the cone in this step.
Unsteady unsteadiness(const Rules &r, const Player &player, const Input &input) {
	const Input moving = going(player, input);
	const float x = deflection(moving.stickX), y = deflection(moving.stickY);
	const float speed = std::min(std::hypot(sideways(input) ? x : 0, y), 1.0f) * (input.lock ? rules::kLocked : 1);
	const float turn = input.twoSticks ? asStick(r, player.stance, lookOf(input.lookX) / rules::kStep) : input.strafe ? 0 : std::abs(x);
	if (zoomed(player)) {
		// The nearer things are brought, the less.
		const float still = input.lock ? rules::kSteadyAim : 1;
		const float aside = input.twoSticks ? asStick(r, player.stance, lookOf(input.lookX) * player.nearer / rules::kScopeTurn / rules::kStep) : std::abs(deflection(input.stickX));
		return {speed, turn, (aside * still / player.nearer - rules::kScopeSteady) / (1 - rules::kScopeSteady)};
	}
	// The lock's turning opens it as the stick's would, and the stick does not turn then.
	return {speed, player.lockedOn != kNobody ? asStick(r, player.stance, player.lockRate) : turn, std::nullopt};
}


template <typename Someone>
void hurtBody(const Arsenal::Body &body, Someone &person, std::size_t part, float points) {
	const rules::Armour through = body.hits.value_or(std::is_same_v<Someone, Player> ? rules::kPlayerArmour : rules::kTheirArmour);
	points *= through.before;
	const float left = through.after * (points - std::min(points, person.armour[part] * through.stops));
	person.armour[part] = std::max(person.armour[part] - through.wears * (points - left), 0.0f);
	points = left;
	const float whole = body.whole[kTorso];
	float torso = person.health * whole;
	if (part == kHead) {
		// What is more than it can take goes on to the torso, but that does not matter any more.
		person.parts[kHead] = std::max(person.parts[kHead] - points, 0.0f);
		if (person.parts[kHead] <= 0) {
			person.health = 0;
		}
		return;
	}
	if (part != kTorso) {
		const float taken = std::min(points, person.parts[part]);
		person.parts[part] -= taken;
		points -= taken;
	}
	torso -= points;
	person.health = whole > 0 ? std::max(torso / whole, 0.0f) : 0;
	if (part == kTorso) {
		for (const std::size_t limb : kLimbs) {
			person.parts[limb] = std::min(person.parts[limb], body.whole[limb] * person.health);
		}
	}
}

// Of shots that do not kill.
bool harmless(const Arsenal &arsenal, const Player &player) { return (player.second ? arsenal.secondDamage : arsenal.damage) < rules::kLeastHarm; }

// docs/re/weapons.md: up and down again, so fast away from where it went off. Those who lie are ours.
void knockDown(const Arsenal &arsenal, Player &player, const Vector &from, float speed) {
	const auto known = [&](Clip clip) { return std::ranges::contains(arsenal.falls, clip, &Arsenal::Fall::clip); };
	if (player.health <= 0 || player.stance == Stance::Prone || !std::ranges::all_of(kBlown, known) || !std::ranges::all_of(kBlownDown, known) || !std::ranges::all_of(kGetsUp, known)) {
		return;
	}
	const float along = (player.position[0] - from[0]) * std::sin(player.yaw) + (player.position[2] - from[2]) * std::cos(player.yaw);
	player.flinch = kBlown[along >= 0 ? 0 : 1];
	player.flinched = 0;
	player.reels = rules::kThrownLies + rules::kGettingUp;
	// Into their own frame, to the right and back (simulation.cpp).
	const float x = player.position[0] - from[0], z = player.position[2] - from[2], away = std::hypot(x, z);
	const float wx = away > 0.01f ? x / away * speed : 0, wz = away > 0.01f ? z / away * speed : 0, s = std::sin(player.yaw), c = std::cos(player.yaw);
	player.velocity = {-c * wx + s * wz, -s * wx - c * wz};
	player.fall = rules::kBlownUp;
	player.grounded = false;
	// What they were at is over.
	player.acting = Act::None;
	player.throwing = player.swap = 0;
	player.gun.reload = 0;
	player.binoculars = false;
	player.lockedOn = kNobody;
	player.scope = 0;
	player.nearer = 0;
	player.climb = player.climbing = 0;
}

// How many fragments reach someone, and where. Gives how many.
template <typename Someone>
int hurtByBlast(const Ground &ground, const Arsenal::Grenade &grenade, const Arsenal::Body &body, Someone &person, const Vector &at, std::uint64_t &random) {
	const Vector chest{person.position[0], person.position[1] + rules::kChest, person.position[2]}, from{at[0], at[1] + 1, at[2]};
	const float away = length(minus(chest, from));
	if (away > grenade.radius || person.health <= 0 || ground.open(from, chest) < 1) {
		return 0;
	}
	const int count = static_cast<int>(std::lround(fragmentsAt(away)));
	constexpr std::array<std::size_t, 5> kOthers{0, 1, 2, 4, 5};
	for (int i = 0; i < count; ++i) {
		const float which = chance(random);
		const std::size_t part = which < rules::kTorsoShare ? kTorso : kOthers[std::min<std::size_t>(static_cast<std::size_t>((which - rules::kTorsoShare) / (1 - rules::kTorsoShare) * 5), 4)];
		hurtBody(body, person, part, grenade.points);
	}
	return count;
}

// What killed someone shows in the parts: all limbs go with the torso, and only one if it was that.
std::span<const Clip> fallsOf(Stance stance, const std::array<float, kParts> &parts, std::uint64_t &random) {
	if (stance == Stance::Crouching) {
		return kFallsCrouching;
	}
	const auto left = [&](std::size_t limb) { return parts[limb] > 0; };
	const bool limbs = std::ranges::any_of(kLimbs, left), limb = limbs && !std::ranges::all_of(kLimbs, left);
	if (!limbs || chance(random) >= rules::kOwnFall) {
		return kFalls;
	}
	return parts[kHead] <= 0 ? std::span<const Clip>(kFallsOfHead) : limb ? std::span<const Clip>(kFallsOfLimb) : kFalls;
}

// Where a fall has taken someone after a time.
std::array<float, 2> along(const Arsenal::Fall &fall, float seconds) {
	const auto last = static_cast<float>(fall.path.size() - 1);
	// docs/re/animations.md: one that does not repeat is faster by its last frame, and stays there.
	const float end = last / static_cast<float>(fall.path.size());
	const float frame = fall.seconds > 0 && end > 0 ? std::min(seconds / (end * fall.seconds) * static_cast<float>(fall.path.size()), last) : last;
	const auto before = static_cast<std::size_t>(frame), after = std::min(before + 1, fall.path.size() - 1);
	const float part = frame - static_cast<float>(before);
	return {std::lerp(fall.path[before][0], fall.path[after][0], part), std::lerp(fall.path[before][1], fall.path[after][1], part)};
}

// Begins and goes on with the fall of who is dead. Nothing where the disc's falls are not known.
template <typename Someone>
const Arsenal::Fall *falls(const Arsenal &arsenal, Someone &one, std::uint64_t &random) {
	if (one.health > 0) {
		one.death = Clip::None;
		one.dying = 0;
		return nullptr;
	}
	if (one.death == Clip::None) {
		// Who lies stays so: it was not seen.
		if (one.stance == Stance::Prone) {
			return nullptr;
		}
		const auto known = [&](Clip clip) { return std::ranges::contains(arsenal.falls, clip, &Arsenal::Fall::clip); };
		if constexpr (std::is_same_v<Someone, Person>) {
			if (arsenal.mate != 0 && one.name == arsenal.mate && known(kMateKilled)) {
				one.death = kMateKilled;
			}
		}
	}
	if (one.death == Clip::None) {
		const auto of = fallsOf(one.stance, one.parts, random);
		std::vector<Clip> known;
		std::ranges::copy_if(of, std::back_inserter(known), [&](Clip clip) { return std::ranges::contains(arsenal.falls, clip, &Arsenal::Fall::clip); });
		if (known.empty()) {
			return nullptr;
		}
		one.death = known[std::min(static_cast<std::size_t>(chance(random) * static_cast<float>(known.size())), known.size() - 1)];
	}
	const auto fall = std::ranges::find(arsenal.falls, one.death, &Arsenal::Fall::clip);
	return fall == arsenal.falls.end() || fall->path.empty() || one.dying >= fall->seconds ? nullptr : &*fall;
}

// Whom something that went off has killed, away from it, where the disc's clips of that are known.
void blow(const Arsenal &arsenal, Person &person, const Vector &at) {
	const auto known = [&](Clip clip) { return std::ranges::contains(arsenal.falls, clip, &Arsenal::Fall::clip); };
	if (person.stance == Stance::Prone || person.restrained || !std::ranges::all_of(kBlown, known) || !std::ranges::all_of(kBlownDown, known)) {
		return;
	}
	const float x = person.position[0] - at[0], z = person.position[2] - at[2], away = std::hypot(x, z), s = std::sin(person.yaw), c = std::cos(person.yaw);
	const float alongX = away > 0.01f ? x / away : -s, alongZ = away > 0.01f ? z / away : -c;
	person.blown = {alongX * rules::kBlownAway, rules::kBlownUp, alongZ * rules::kBlownAway};
	person.death = kBlown[alongX * s + alongZ * c >= 0 ? 0 : 1];
	person.dying = 0;
}

// One step through the air. Whether that was the last.
bool flight(const Ground &ground, Person &person) {
	person.blown[1] -= rules::kGravity * rules::kStep;
	Vector to = plus(person.position, person.blown, rules::kStep);
	const auto clear = ground.clear(to);
	to[0] += clear[0];
	to[2] += clear[1];
	const auto under = [&] { return ground.support(to[0], to[2], person.position[1] + rules::kClimb); };
	auto support = under();
	if (!support) {
		to[0] = person.position[0];
		to[2] = person.position[2];
		support = under();
	}
	person.position = to;
	if (support) {
		person.position[1] = std::max(to[1], support->feet);
	}
	if (support && (person.blown[1] > 0 || support->feet < to[1])) {
		return false;
	}
	person.blown = {};
	return true;
}

// The dead, through the air and down. Whether they still were.
bool flies(const Ground &ground, Person &person) {
	if (person.health > 0 || person.blown == Vector{}) {
		return false;
	}
	person.dying += rules::kStep;
	if (flight(ground, person)) {
		person.death = kBlownDown[person.death == kBlown[0] ? 0 : 1];
		person.dying = 0;
	}
	return true;
}

// And those who live.
void thrown(const Ground &ground, const Arsenal &arsenal, Person &person) {
	if (person.health <= 0) {
		return;
	}
	if (person.blown == Vector{}) {
		const auto lies = std::ranges::find(kBlownDown, person.flinch);
		if (lies != kBlownDown.end() && person.flinched >= rules::kThrownLies) {
			person.flinch = kGetsUp[static_cast<std::size_t>(lies - kBlownDown.begin())];
			person.flinched = 0;
		}
		return;
	}
	const auto known = [&](Clip clip) { return std::ranges::contains(arsenal.falls, clip, &Arsenal::Fall::clip); };
	if (!std::ranges::all_of(kBlown, known) || !std::ranges::all_of(kBlownDown, known) || !std::ranges::all_of(kGetsUp, known) || person.restrained || person.stance == Stance::Prone) {
		person.blown = {};
		return;
	}
	// The way they face or backwards, as it is when it begins.
	if (!std::ranges::contains(kBlown, person.flinch)) {
		person.flinch = kBlown[person.blown[0] * std::sin(person.yaw) + person.blown[2] * std::cos(person.yaw) >= 0 ? 0 : 1];
		person.flinched = 0;
	}
	const bool backwards = person.flinch == kBlown[1];
	if (backwards) {
		const float off = std::remainder(std::atan2(-person.blown[0], -person.blown[2]) - person.yaw, 2 * rules::kHalfTurn), most = rules::kThrownTurns * rules::kStep;
		person.yaw = std::remainder(person.yaw + std::clamp(off, -most, most), 2 * rules::kHalfTurn);
	}
	person.reels = rules::kThrownLies + rules::kGettingUp;
	if (flight(ground, person)) {
		person.flinch = kBlownDown[backwards ? 1 : 0];
		person.flinched = 0;
	}
}

// The player, who lies until they have got up.
void getUp(Player &player) {
	player.reels = player.health > 0 ? std::max(player.reels - rules::kStep, 0.0f) : 0;
	player.flinched += rules::kStep;
	const auto flies = std::ranges::find(kBlown, player.flinch), lies = std::ranges::find(kBlownDown, player.flinch);
	if (player.reels <= 0) {
		player.flinch = Clip::None;
		player.flinched = 0;
	} else if (flies != kBlown.end()) {
		player.reels = rules::kThrownLies + rules::kGettingUp;
		if (player.grounded) {
			player.flinch = kBlownDown[static_cast<std::size_t>(flies - kBlown.begin())];
			player.flinched = 0;
		}
	} else if (lies != kBlownDown.end() && player.flinched >= rules::kThrownLies) {
		player.flinch = kGetsUp[static_cast<std::size_t>(lies - kBlownDown.begin())];
		player.flinched = 0;
	}
}

void die(const Ground &ground, const Arsenal &arsenal, State &state) {
	getUp(state.player);
	if (falls(arsenal, state.player, state.random) != nullptr) {
		state.player.dying += rules::kStep;
	}
	for (Person &person : state.people) {
		person.reels = person.health > 0 ? std::max(person.reels - rules::kStep, 0.0f) : 0;
		person.flinched = person.reels > 0 ? person.flinched + rules::kStep : 0;
		person.flinch = person.reels > 0 ? person.flinch : Clip::None;
		thrown(ground, arsenal, person);
		// Whole again, who was dead.
		if (const Arsenal::Body *body = person.health > 0 && person.death != Clip::None ? bodyOf(arsenal, person) : nullptr) {
			person.parts = body->whole;
		}
		if (flies(ground, person)) {
			continue;
		}
		const Arsenal::Fall *fall = falls(arsenal, person, state.random);
		if (fall == nullptr) {
			continue;
		}
		const auto from = along(*fall, person.dying), to = along(*fall, person.dying + rules::kStep);
		person.dying += rules::kStep;
		const float right = to[0] - from[0], back = to[1] - from[1], s = std::sin(person.yaw), c = std::cos(person.yaw);
		Vector at{person.position[0] - right * c - back * s, person.position[1], person.position[2] + right * s - back * c};
		const auto clear = ground.clear(at);
		at[0] += clear[0];
		at[2] += clear[1];
		if (const auto support = ground.support(at[0], at[2], at[1] + rules::kClimb); support && person.position[1] - support->feet <= rules::kClimb) {
			person.position = {at[0], support->feet, at[2]};
		}
	}
}

// Whoever sees it go off: the player for a while, others cower, and some of those who fight give up.
void dazzle(const Ground &ground, const Arsenal &arsenal, State &state, const Arsenal::Grenade &grenade, const Vector &at) {
	const Vector from{at[0], at[1] + 1, at[2]};
	const auto reached = [&](const Vector &head) { return length(minus(head, from)) <= grenade.radius && ground.open(from, head) >= 1; };
	Player &player = state.player;
	const Vector head{player.position[0], player.position[1] + eyeHeight(player), player.position[2]};
	if (player.health > 0 && reached(head)) {
		const float off = std::abs(std::remainder(std::atan2(at[0] - head[0], at[2] - head[2]) - player.yaw, 2 * rules::kHalfTurn));
		const float white = rules::kDazzle - rules::kDazzleLess * length(minus(head, from));
		player.dazzle = std::clamp(std::max(player.dazzle, off < rules::kHalfTurn / 2 ? white : white * rules::kDazzleAway), 0.0f, rules::kMostDazzle);
	}
	for (Person &person : state.people) {
		if (!hostile(arsenal, person) || person.restrained || person.surrendered || !there(arsenal, player, person) || !reached(chestOf(person))) {
			continue;
		}
		if (person.mind.alarmed && chance(state.random) < rules::kGivesUp) {
			person.surrendered = true;
			continue;
		}
		person.reels = rules::kCowering;
		person.flinched = 0;
		person.flinch = std::ranges::contains(arsenal.falls, kCowers, &Arsenal::Fall::clip) ? kCowers : Clip::None;
	}
}

// Whom gas reaches coughs, and gives up after that. Smoke only hangs.
void gas(const Ground &ground, const Arsenal &arsenal, State &state) {
	for (Person &person : state.people) {
		if (person.flinch == kCoughs && person.reels <= rules::kStep && person.health > 0) {
			person.surrendered = true;
		}
	}
	for (Cloud &cloud : state.clouds) {
		cloud.since += rules::kStep;
		cloud.left -= rules::kStep;
		for (Person &person : state.people) {
			if (cloud.smoke || cloud.since < rules::kGasSpreads || person.flinch == kCoughs || !hostile(arsenal, person) || person.restrained || person.surrendered || !there(arsenal, state.player, person)) {
				continue;
			}
			const Vector chest = chestOf(person), from{cloud.at[0], cloud.at[1] + 1, cloud.at[2]};
			if (length(minus(chest, from)) <= cloud.radius && ground.open(from, chest) >= 1) {
				person.flinch = kCoughs;
				person.flinched = 0;
				person.reels = rules::kCoughing;
			}
		}
	}
	std::erase_if(state.clouds, [](const Cloud &cloud) { return cloud.left <= 0; });
}

// own: the player's, whose kills count for the results.
void burst(const Ground &ground, const Arsenal &arsenal, State &state, const Arsenal::Grenade &grenade, const Vector &at, bool own = false) {
	state.blasts.push_back(at);
	for (Person &person : state.people) {
		const Arsenal::Body *body = bodyOf(arsenal, person);
		if (body != nullptr && there(arsenal, state.player, person)) {
			const bool lived = person.health > 0;
			const int struck = hurtByBlast(ground, grenade, *body, person, at, state.random);
			if (lived && person.health <= 0) {
				blow(arsenal, person, at);
				// docs/re/gameplay-stats.md: the game counts them by weapon; that they are kills as well is ours.
				if (own) {
					for (std::uint16_t *counter : {&state.tally.blastKills, &state.tally.kills}) {
						*counter = static_cast<std::uint16_t>(std::min<int>(*counter + 1, UINT16_MAX));
					}
				}
			} else if (struck > 0) {
				// docs/re/weapons.md: who lives is knocked down too.
				throwBack(person, at);
			}
		}
	}
	if (hurtByBlast(ground, grenade, arsenal.player, state.player, at, state.random) > 0) {
		knockDown(arsenal, state.player, at, rules::kBlownAway);
	}
}

// What something thrown is, or none.
const Arsenal::Grenade *thrownAs(const Arsenal &arsenal, const Thrown &one) {
	if (one.item != 0) {
		const auto found = arsenal.carried.find(one.item);
		return found == arsenal.carried.end() ? nullptr : &found->second;
	}
	if (one.sort < arsenal.grenades.size()) {
		return &arsenal.grenades[one.sort];
	}
	const std::size_t fired = one.sort - std::size_t{kFired};
	return fired < arsenal.rounds.size() && arsenal.rounds[fired].speed > 0 ? &arsenal.rounds[fired] : nullptr;
}

void goOff(const Ground &ground, const Arsenal &arsenal, State &state, const Thrown &one) {
	const Arsenal::Grenade &grenade = *thrownAs(arsenal, one);
	if (grenade.gas || grenade.smoke) {
		if (state.clouds.size() < kMostClouds) {
			state.clouds.push_back({one.position, grenade.smoke ? rules::kSmokeRadius : grenade.radius, 0, grenade.smoke ? rules::kSmokeHangs : rules::kGasHangs, grenade.smoke});
		}
		return;
	}
	if (grenade.knocks) {
		const Vector from{one.position[0], one.position[1] + 1, one.position[2]};
		for (Person &person : state.people) {
			const Vector chest = chestOf(person);
			if (person.health > 0 && there(arsenal, state.player, person) && length(minus(chest, from)) <= rules::kStings && ground.open(from, chest) >= 1) {
				throwBack(person, one.position, rules::kStungAway);
			}
		}
		const Vector own{state.player.position[0], state.player.position[1] + eyeHeight(state.player) / 2, state.player.position[2]};
		if (length(minus(own, from)) <= rules::kStings && ground.open(from, own) >= 1) {
			knockDown(arsenal, state.player, one.position, 0);
		}
		return;
	}
	if (grenade.dazzles) {
		dazzle(ground, arsenal, state, grenade, one.position);
		return;
	}
	burst(ground, arsenal, state, grenade, one.position, one.item == 0);
}

// One step of what was thrown.
void fly(const Ground &ground, Thrown &one) {
	if (one.velocity == Vector{}) {
		return;
	}
	one.velocity[1] -= rules::kDrop * rules::kStep;
	const Vector to = plus(one.position, one.velocity, rules::kStep);
	const float open = ground.open(one.position, to);
	if (open >= 1) {
		one.position = to;
		return;
	}
	// Not quite to what it hits, so that it stays on this side.
	const Vector way = minus(to, one.position);
	one.position = plus(one.position, way, std::max(open - 0.05f / std::max(length(way), 0.05f), 0.0f));
	const auto under = ground.support(one.position[0], one.position[2], one.position[1] + 1);
	Vector normal{0, 1, 0};
	if (under && one.position[1] - under->feet < 2) {
		normal = under->normal;
	} else {
		// A wall, straight against the way it goes.
		const float across = std::hypot(one.velocity[0], one.velocity[2]);
		normal = across > 1e-3f ? Vector{-one.velocity[0] / across, 0, -one.velocity[2] / across} : normal;
	}
	const float against = dot(one.velocity, normal);
	const Vector along = plus(one.velocity, normal, -against);
	one.velocity = plus(scaled(along, rules::kBounceOn), normal, -std::min(against, 0.0f) * rules::kBounceOff);
	if (length(one.velocity) < rules::kRests) {
		one.velocity = {};
	}
}

void fly(const Ground &ground, const Arsenal &arsenal, State &state) {
	std::vector<Thrown> left;
	for (Thrown one : state.thrown) {
		const Arsenal::Grenade *what = thrownAs(arsenal, one);
		if (what == nullptr) {
			continue;
		}
		one.left -= rules::kStep;
		if (what->speed > 0) {
			one.velocity[1] -= what->drop * rules::kStep;
			const Vector to = plus(one.position, one.velocity, rules::kStep);
			const float part = firstOn(ground, arsenal, state, one.position, to).part;
			const float far = std::max(length(minus(to, one.position)), 0.05f);
			// Not quite to what it meets, so that it goes off on this side.
			one.position = plus(one.position, minus(to, one.position), part < 1 ? std::max(part - 0.05f / far, 0.0f) : 1);
			one.left = part < 1 ? 0 : one.left;
		} else {
			fly(ground, one);
		}
		// What falls out of the level does not go off.
		if (one.left <= 0) {
			goOff(ground, arsenal, state, one);
		} else if (one.position[1] > -rules::kLowest) {
			left.push_back(one);
		}
	}
	state.thrown = std::move(left);
}

// What leaves the hand, if it is let go of now.
Thrown leaving(const Player &player, std::uint8_t sort) {
	const float speed = throwSpeed(player.throwing), up = rules::kThrowUp + std::max(player.pitch - rules::kPitchRest, 0.0f);
	const float s = std::sin(player.yaw), c = std::cos(player.yaw), ahead = speed * std::cos(up);
	Thrown one;
	one.sort = sort;
	one.position = {player.position[0] - c * rules::kThrowRight, player.position[1] + eyeHeight(player) + rules::kThrowOverEye, player.position[2] + s * rules::kThrowRight};
	one.velocity = {s * ahead + c * rules::kThrowInward, speed * std::sin(up), c * ahead - s * rules::kThrowInward};
	one.left = rules::kFuse;
	return one;
}

void throwOne(const Arsenal &arsenal, State &state) {
	Player &player = state.player;
	const std::uint8_t sort = player.hands == Hands::Grenade ? 0 : 1;
	if (player.grenades[sort] == 0 || state.thrown.size() >= kMostThrown) {
		return;
	}
	--player.grenades[sort];
	Thrown one = leaving(player, sort);
	one.left = arsenal.grenades[sort].fuse > 0 ? arsenal.grenades[sort].fuse : rules::kFuse;
	player.threw = rules::kThrowing[of(player.stance)];
	state.thrown.push_back(one);
	if (player.grenades[sort] == 0) {
		player.hands = player.second ? Hands::Second : Hands::First;
		player.swap = rules::kSwap;
	}
}

// docs/re/weapons.md: from where the player looks, along the reticle. After the last, the weapon that was in the hands.
void fireRocket(const Ground &ground, const Arsenal &arsenal, State &state) {
	Player &player = state.player;
	(void)ground;
	if (player.rockets == 0 || state.thrown.size() >= kMostThrown) {
		return;
	}
	const Vector eye = eyeOf(player, eyeHeight(player)), way = facingOf(player), from = plus(eye, way, eyeBack(player));
	Thrown one;
	one.sort = kRocket;
	one.position = from;
	one.velocity = scaled(way, arsenal.rounds[2].speed);
	one.left = rules::kRoundFlies;
	state.thrown.push_back(one);
	state.shots.push_back({from, plus(from, way, 1), kNobody, kThePlayer});
	--player.rockets;
	if (player.rockets == 0) {
		player.hands = player.second ? Hands::Second : Hands::First;
		player.swap = rules::kSwap;
	}
}

// What is pressed while the wheel is open.
void choose(const Arsenal &arsenal, Player &player, const Input &input) {
	if (input.reload && player.medkits > 0 && player.health < 1) {
		// At once, and not the armour.
		player.health = 1;
		player.parts = arsenal.player.whole;
		--player.medkits;
		player.chosen = true;
		return;
	}
	if (input.stance) {
		// Looked through with the camera that looks around.
		player.binoculars = player.freeLook = true;
		player.chosen = true;
		return;
	}
	Hands wanted = player.hands;
	if (input.reload && player.rockets > 0 && arsenal.rounds[2].speed > 0) {
		// docs/re/weapons.md: square, where a medkit would be.
		wanted = Hands::Launcher;
	} else if (input.reload && player.mines > 0) {
		// docs/re/weapons.md: so are Claymores.
		wanted = Hands::Mine;
	} else if (input.strafe && arsenal.weapon) {
		wanted = Hands::First;
	} else if (input.lock && arsenal.second) {
		wanted = Hands::Second;
	} else if (input.fire && player.grenades[0] > 0) {
		wanted = Hands::Grenade;
	} else if (input.circle && player.grenades[1] > 0) {
		wanted = Hands::OtherGrenade;
	}
	if (wanted == player.hands) {
		return;
	}
	player.chosen = true;
	player.hands = wanted;
	player.swap = rules::kSwap;
	player.throwing = 0;
	if ((wanted == Hands::First && player.second) || (wanted == Hands::Second && !player.second)) {
		const float held = player.gun.modeHeld;
		std::swap(player.gun, player.other);
		player.second = !player.second;
		player.gun.modeHeld = held;
		player.gun.reload = 0;
	}
	player.gun.burst = 0;
	player.gun.ready = rules::kReady;
}

}  // namespace

void throwBack(Person &person, const Vector &from, float speed) {
	const float x = person.position[0] - from[0], z = person.position[2] - from[2], away = std::hypot(x, z);
	if (person.health > 0 && away > 0.01f) {
		person.blown = {x / away * speed, rules::kBlownUp, z / away * speed};
	}
}

std::optional<Thrown> throwFrom(const Arsenal &arsenal, State &state, const Person &person, std::uint32_t item, const Vector &to) {
	const auto found = arsenal.carried.find(item);
	if (found == arsenal.carried.end() || state.thrown.size() >= kMostThrown || item == 0) {
		return std::nullopt;
	}
	Thrown one;
	one.item = item;
	one.position = chestOf(person);
	one.position[1] += rules::kThrowOverChest;
	// Half way up, as fast as it takes to land there on level ground, and no faster than the player throws (ours).
	const float x = to[0] - one.position[0], z = to[2] - one.position[2], away = std::hypot(x, z);
	const float speed = std::min(std::sqrt(rules::kDrop * away), rules::kThrows.back().speed), along = speed * std::sqrt(0.5f);
	one.velocity = {away > 0.01f ? x / away * along : 0, along, away > 0.01f ? z / away * along : 0};
	one.left = found->second.fuse > 0 ? found->second.fuse : rules::kFuse;
	state.thrown.push_back(one);
	return one;
}

bool throughSmoke(const State &state, const Vector &from, const Vector &to) {
	const Vector way = minus(to, from);
	const float all = dot(way, way);
	return std::ranges::any_of(state.clouds, [&](const Cloud &cloud) {
		const float part = all > 0 ? std::clamp(dot(minus(cloud.at, from), way) / all, 0.0f, 1.0f) : 0;
		return cloud.smoke && length(minus(cloud.at, plus(from, way, part))) <= cloud.radius;
	});
}

float chance(std::uint64_t &random) {
	random += 0x9E3779B97F4A7C15;
	std::uint64_t z = random;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
	z ^= z >> 31;
	return static_cast<float>(z >> 40) * 0x1p-24f;
}

namespace {

// The stinger: next to no blast.
bool knocksDown(const formats::Ammunition &one) { return one.blast > 0 && one.blast <= rules::kLeastBlast && one.radius > 0 && !one.dazzles; }

bool leaksGas(const formats::Ammunition &one) { return one.blast <= 0 && one.radius > 0 && !one.dazzles; }

// What a launcher fires: it goes off, and is slow.
bool firesRounds(const formats::Ammunition &one) { return one.blast > rules::kLeastBlast && one.radius > 0 && one.speed > 0 && one.speed <= rules::kFastestRound; }

// One with neither blast nor radius, and which goes off at some time, is smoke.
bool givesSmoke(const formats::Ammunition &one) { return one.blast <= 0 && one.radius <= 0 && !one.dazzles && one.fuse > 0; }

}  // namespace

Use useOf(const formats::Firearm &thing, const formats::Ammunition &ammunition) {
	// CRC-32 of MEDKIT and CLAYMORE, the internal names that the disc's strings give them. docs/re/weapons.md
	constexpr std::uint32_t kMedkit = 0xB713A3C2, kClaymore = 0x2C1FB1CD;
	if (thing.sort == formats::kEquipment && thing.name == kClaymore) {
		return Use::Mine;
	}
	if (thing.sort == formats::kGrenade) {
		return ammunition.blast > rules::kLeastBlast || ammunition.dazzles || leaksGas(ammunition) || givesSmoke(ammunition) || knocksDown(ammunition) ? Use::Grenade : Use::None;
	}
	if (thing.sort == formats::kEquipment) {
		return thing.name == kMedkit ? Use::Medkit : firesRounds(ammunition) ? Use::Launcher : Use::None;
	}
	return thing.interval > 0 && (firesRounds(ammunition) || (ammunition.damage > 0 && ammunition.radius <= 0)) ? Use::Gun : Use::None;
}

namespace {

Arsenal::Grenade grenadeOf(const formats::Firearm &found, const formats::Ammunition &ammunition) {
	return {found.name, rules::kDamage * rules::kFragment * ammunition.blast * found.damage, ammunition.radius, 0, found.text, ammunition.fuse + rules::kFuseMore, ammunition.dazzles, leaksGas(ammunition), givesSmoke(ammunition), knocksDown(ammunition)};
}

}  // namespace

std::vector<std::uint32_t> sideOf(const formats::Mission &mission) {
	const formats::Mission::Team &team = mission.team;
	std::vector<std::uint32_t> out;
	if (team.player < mission.named.size()) {
		out.push_back(mission.named[team.player].type);
	}
	for (std::size_t i = 0; i < std::min(team.count, mission.named.size()); ++i) {
		if (!std::ranges::contains(out, mission.named[i].type)) {
			out.push_back(mission.named[i].type);
		}
	}
	return out;
}

Arsenal arsenal(const formats::Characters &characters, const formats::Firearms &firearms, std::span<const std::uint32_t> side, const Rules &rules) {
	Arsenal out;
	for (const formats::Characters::Type &type : characters.types) {
		const bool armed = !std::ranges::contains(side, type.name) && !type.items.empty();
		std::optional<Arsenal::Gun> gun;
		if (armed) {
			// The first is what they hold.
			const auto found = std::ranges::find(firearms.weapons, type.items.front(), &formats::Firearm::name);
			if (found != firearms.weapons.end() && found->ammunition < firearms.ammunition.size() && found->interval > 0 && found->sort != formats::kGrenade && found->sort != formats::kEquipment) {
				const formats::Ammunition &ammunition = firearms.ammunition[found->ammunition];
				gun = {rules::kDamage * found->damage * ammunition.damage, found->effective, found->farthest, found->interval, found->rounds, ammunition.heard, ammunition.struck};
			}
		}
		std::vector<std::uint32_t> throws;
		for (const std::uint32_t item : type.items) {
			const auto found = std::ranges::find(firearms.weapons, item, &formats::Firearm::name);
			constexpr std::size_t kMostThrows = 8;
			if (found != firearms.weapons.end() && found->sort == formats::kGrenade && found->ammunition < firearms.ammunition.size() &&
				useOf(*found, firearms.ammunition[found->ammunition]) == Use::Grenade && throws.size() < kMostThrows && !std::ranges::contains(throws, item)) {
				throws.push_back(item);
			}
		}
		out.bodies.try_emplace(type.name, Arsenal::Body{type.whole, type.armour, armed, gun, std::move(throws), rules.theirArmour});
	}
	if (characters.types.empty()) {
		return out;
	}
	for (const formats::Firearm &one : firearms.weapons) {
		if (one.ammunition < firearms.ammunition.size()) {
			const formats::Ammunition &ammunition = firearms.ammunition[one.ammunition];
			if (one.sort == formats::kGrenade && useOf(one, ammunition) == Use::Grenade) {
				out.carried.try_emplace(one.name, grenadeOf(one, ammunition));
			}
			if (ammunition.blast > rules::kLeastBlast && ammunition.radius > 0) {
				Arsenal::Grenade bomb;
				bomb.name = one.name;
				bomb.points = rules::kDamage * rules::kFragment * ammunition.blast * one.damage;
				bomb.radius = ammunition.radius;
				out.bombs.try_emplace(one.name, bomb);
			}
		}
	}
	const auto mine = side.empty() ? characters.types.begin() : std::ranges::find(characters.types, side.front(), &formats::Characters::Type::name);
	const formats::Characters::Type &player = mine != characters.types.end() ? *mine : characters.types.front();
	out.player = {player.whole, player.armour, false, {}, {}, rules.playerArmour};
	std::size_t weapons = 0, grenades = 0;
	for (std::size_t i = 0; i < player.items.size(); ++i) {
		const auto found = std::ranges::find(firearms.weapons, player.items[i], &formats::Firearm::name);
		if (found == firearms.weapons.end() || found->ammunition >= firearms.ammunition.size()) {
			continue;
		}
		const formats::Ammunition &ammunition = firearms.ammunition[found->ammunition];
		const int all = found->magazines * found->rounds;
		const Use use = useOf(*found, ammunition);
		if (found->sort == formats::kGrenade) {
			// A place on the wheel each, whether it is of use or not.
			if (grenades < out.grenades.size() && use == Use::Grenade) {
				out.grenades[grenades] = grenadeOf(*found, ammunition);
				out.grenades[grenades].count = static_cast<std::uint8_t>(std::min(all, 255));
			}
			++grenades;
		} else if (use == Use::Launcher && out.rounds[2].speed <= 0) {
			Arsenal::Grenade &round = out.rounds[2];
			round.name = found->name;
			round.points = rules::kDamage * rules::kFragment * ammunition.blast * found->damage;
			round.radius = ammunition.radius;
			round.speed = ammunition.speed;
			round.count = static_cast<std::uint8_t>(std::min(all, 255));
			round.text = found->text;
		} else if (use == Use::Medkit) {
			out.medkits = static_cast<std::uint8_t>(std::min(all, 255));
			out.medkitText = found->text;
		} else if (use == Use::Mine && out.mines == 0) {
			out.mines = static_cast<std::uint8_t>(std::min(all, 255));
			out.mineName = found->name;
			out.mineText = found->text;
		} else if (weapons < 2 && i == weapons && found->interval > 0) {
			(weapons == 0 ? out.weapon : out.second) = *found;
			(weapons == 0 ? out.weapon : out.second)->magazines = static_cast<std::uint16_t>(std::min(found->magazines * rules.loadout, 0x7FFF));
			(weapons == 0 ? out.damage : out.secondDamage) = rules::kDamage * found->damage * ammunition.damage;
			(weapons == 0 ? out.heard : out.secondHeard) = ammunition.heard;
			(weapons == 0 ? out.struck : out.secondStruck) = ammunition.struck;
			if (use == Use::Gun && firesRounds(ammunition)) {
				Arsenal::Grenade &round = out.rounds[weapons];
				round.name = found->name;
				round.points = rules::kDamage * rules::kFragment * ammunition.blast * found->damage;
				round.radius = ammunition.radius;
				round.speed = ammunition.speed;
				(weapons == 0 ? out.damage : out.secondDamage) = round.points;
			}
			++weapons;
		}
	}
	if (const auto &load = rules.load) {
		float carried = (out.weapon ? 0 : load->noFirst) + (out.second ? 0 : load->noSecond);
		for (const std::uint32_t item : player.items) {
			const auto found = std::ranges::find(firearms.weapons, item, &formats::Firearm::name);
			carried += found != firearms.weapons.end() ? found->weight : 0;
		}
		const float over = load->heaviest > load->lightest ? std::clamp((carried - load->lightest) / (load->heaviest - load->lightest), 0.0f, 1.0f) : 0;
		out.burden = 1 - load->slowest * over;
	}
	// After five things the attachments: two of the first weapon, one of the second.
	constexpr std::size_t kThings = 5, kOfFirst = 2, kOfSecond = 1;
	for (std::size_t i = kThings; i < std::min(player.items.size(), kThings + kOfFirst + kOfSecond); ++i) {
		const auto found = std::ranges::find(firearms.scopes, player.items[i], &formats::Scope::name);
		if (found != firearms.scopes.end()) {
			(i < kThings + kOfFirst ? out.scope : out.secondScope) = found->times;
		}
	}
	return out;
}

const std::optional<formats::Firearm> &weaponOf(const Arsenal &arsenal, const Player &player) { return player.second ? arsenal.second : arsenal.weapon; }

bool hostile(const Arsenal &arsenal, const Person &person) {
	const auto body = arsenal.bodies.find(person.type);
	return body != arsenal.bodies.end() && body->second.hostile && (person.side & kFriend) == 0;
}

void arm(const Scatter &scatter, const Arsenal &arsenal, State &state) {
	Player &player = state.player;
	const auto loaded = [&](const std::optional<formats::Firearm> &weapon) {
		Gun gun;
		if (weapon) {
			gun.rounds = weapon->rounds;
			gun.mode = firstMode(weapon->modes);
			gun.reserve = static_cast<std::uint16_t>(std::clamp(weapon->magazines * weapon->rounds - weapon->rounds, 0, 0xFFFF));
			gun.cone = scatter.rest(*weapon, player.stance);
		}
		return gun;
	};
	player.gun = loaded(arsenal.weapon);
	player.other = loaded(arsenal.second);
	player.grenades = {arsenal.grenades[0].count, arsenal.grenades[1].count};
	player.medkits = arsenal.medkits;
	player.burden = arsenal.burden;
	player.rockets = arsenal.rounds[2].speed > 0 ? arsenal.rounds[2].count : std::uint8_t{0};
	player.mines = arsenal.mines;
	player.parts = arsenal.player.whole;
	player.armour = arsenal.player.armour;
	for (Person &person : state.people) {
		if (const Arsenal::Body *body = bodyOf(arsenal, person)) {
			person.parts = body->whole;
			person.armour = body->armour;
		}
	}
}

void rearm(const Scatter &scatter, const Arsenal &arsenal, State &state) {
	Player &player = state.player;
	const auto parts = player.parts, armour = player.armour;
	std::vector<std::pair<std::array<float, kParts>, std::array<float, kParts>>> others;
	for (const Person &person : state.people) {
		others.emplace_back(person.parts, person.armour);
	}
	arm(scatter, arsenal, state);
	player.parts = parts;
	player.armour = armour;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		std::tie(state.people[i].parts, state.people[i].armour) = others[i];
	}
	player.hands = Hands::First;
	player.second = false;
	player.swap = player.throwing = 0;
	player.scope = 0;
	player.nearer = 0;
}

float Arsenal::Gun::pointsAt(float distance) const {
	if (distance > farthest) {
		return 0;
	}
	return distance <= effective ? points : points * (1 - (distance * distance - effective * effective) / (farthest * farthest - effective * effective));
}

float pointsAt(const Arsenal &arsenal, const Player &player, float distance) {
	const formats::Firearm &weapon = *weaponOf(arsenal, player);
	return Arsenal::Gun{player.second ? arsenal.secondDamage : arsenal.damage, weapon.effective, weapon.farthest, weapon.interval, weapon.rounds}.pointsAt(distance);
}

void hurt(const Arsenal::Body &body, Person &person, std::size_t part, float points) { hurtBody(body, person, part, points); }

void hurt(const Arsenal::Body &body, Player &player, std::size_t part, float points) { hurtBody(body, player, part, points); }

float fragmentsAt(float away) {
	std::size_t i = 1;
	while (i + 1 < rules::kReach.size() && away > rules::kReach[i].away) {
		++i;
	}
	const rules::Reach &a = rules::kReach[i - 1], &b = rules::kReach[i];
	return a.fragments + (b.fragments - a.fragments) * std::clamp((away - a.away) / (b.away - a.away), 0.0f, 1.0f);
}

float throwSpeed(float held) {
	std::size_t i = 1;
	while (i + 1 < rules::kThrows.size() && held > rules::kThrows[i].held) {
		++i;
	}
	const rules::Throw &a = rules::kThrows[i - 1], &b = rules::kThrows[i];
	return a.speed + (b.speed - a.speed) * std::clamp((held - a.held) / (b.held - a.held), 0.0f, 1.0f);
}

void step(const Ground &ground, const Rules &r, const Scatter &scatter, const Arsenal &arsenal, State &state, const Input &raw) {
	state.shots.clear();
	state.blasts.clear();
	for (const Fired &one : state.fired) {
		if (const auto bomb = arsenal.bombs.find(one.weapon); bomb != arsenal.bombs.end()) {
			burst(ground, arsenal, state, bomb->second, one.place);
		}
	}
	state.fired.clear();
	gas(ground, arsenal, state);
	die(ground, arsenal, state);
	state.player.dazzle = std::max(state.player.dazzle - rules::kDazzleGoes * rules::kStep, 0.0f);
	fly(ground, arsenal, state);
	Player &player = state.player;
	Gun &gun = player.gun;
	// While the wheel is open the buttons choose from it.
	const bool open = raw.mode && gun.modeHeld >= rules::kModeHeld;
	const Input input = beside(player, raw);
	const bool pressed = input.fire && !gun.heldFire;
	const bool released = !raw.fire && gun.heldFire;
	gun.heldFire = raw.fire;
	if (!weaponOf(arsenal, player) || player.health <= 0) {
		return;
	}
	if (open && !player.chosen) {
		choose(arsenal, player, raw);
	}
	// Any press of it, once the wheel is closed, puts them away.
	if (player.binoculars && raw.stance && !raw.mode && !player.chosen) {
		player.binoculars = player.freeLook = false;
		player.pitch = rules::kPitchRest;
		player.heldStance = true;
	}
	look(arsenal, player, raw, open);
	const formats::Firearm &weapon = *weaponOf(arsenal, player);
	lock(ground, r, arsenal, state, input);

	player.swap = std::max(player.swap - rules::kStep, 0.0f);
	player.threw = std::max(player.threw - rules::kStep, 0.0f);
	gun.wait = std::max(gun.wait - rules::kStep, 0.0f);
	gun.ready = std::max(gun.ready - rules::kStep, 0.0f);
	gun.reload = std::max(gun.reload - rules::kStep, 0.0f);
	scatter.follow(weapon, player.stance, unsteadiness(r, player, input), gun);

	// Once for each time that it is held.
	const float held = input.reload ? std::min(gun.reloadHeld + rules::kStep, rules::kReloadHeld) : 0;
	if (held >= rules::kReloadHeld && gun.reloadHeld < rules::kReloadHeld && gun.rounds < weapon.rounds && gun.reserve > 0) {
		load(player, weapon);
		gun.ready = rules::kReady;
	}
	gun.reloadHeld = held;

	if (input.mode) {
		gun.modeHeld = std::min(gun.modeHeld + rules::kStep, rules::kModeHeld);
	} else {
		player.chosen = false;
		if (gun.modeHeld > 0 && gun.modeHeld < rules::kModeHeld) {
			gun.mode = modeAfter(weapon.modes, gun.mode);
		}
		gun.modeHeld = 0;
	}

	if (player.hands == Hands::Grenade || player.hands == Hands::OtherGrenade) {
		gun.burst = 0;
		if (player.swap > 0 || open) {
			player.throwing = 0;
		} else if (input.fire && (pressed || player.throwing > 0)) {
			player.throwing = std::min(player.throwing + rules::kStep, rules::kThrows.back().held);
		} else if (released && player.throwing > 0) {
			throwOne(arsenal, state);
			player.throwing = 0;
		}
		return;
	}
	if (player.hands == Hands::Launcher) {
		gun.burst = 0;
		if (player.swap <= 0 && !open && pressed) {
			fireRocket(ground, arsenal, state);
		}
		return;
	}
	if (player.hands == Hands::Mine) {
		gun.burst = 0;
		// docs/re/weapons.md: each press of cross kneels, and one lies when it is over (sim::act).
		if (player.swap <= 0 && !open && pressed && player.mines > 0 && player.acting == Act::None && player.grounded) {
			player.acting = Act::Mine;
			player.actingLeft = rules::kLaying;
		}
		return;
	}
	if (player.swap > 0) {
		gun.burst = 0;
		return;
	}
	if (pressed) {
		// Who has it lowered raises it first.
		if (gun.ready > 0) {
			gun.burst = gun.mode == formats::kAutomatic ? kEndless : gun.mode == formats::kBurst ? rules::kBurst : 1;
		}
		gun.ready = rules::kReady;
	}
	if (!input.fire) {
		gun.burst = 0;
	}
	if (gun.burst == 0 || gun.wait > 0 || gun.reload > 0) {
		return;
	}
	if (gun.rounds > 0) {
		shoot(ground, r, scatter, arsenal, state);
		--gun.rounds;
		gun.burst = gun.burst == kEndless ? gun.burst : static_cast<std::uint8_t>(gun.burst - 1);
		gun.wait = harmless(arsenal, player) ? rules::kPump : weapon.interval;
		gun.ready = rules::kReady;
	}
	if (gun.rounds == 0 && gun.reserve > 0) {
		load(player, weapon);
	}
}

std::optional<std::uint32_t> aimedAtWhom(const Ground &ground, const Rules &rules, const Arsenal &arsenal, const State &state) {
	return whom(ground, rules, arsenal, state);
}

void flinch(const Arsenal &arsenal, Person &person, std::size_t part, std::uint64_t &random) {
	// One that goes on is not begun again.
	if (person.health <= 0 || person.restrained || person.flinch != Clip::None || (person.side & kMateSide) == kMateSide) {
		return;
	}
	if (part == kTorso) {
		person.reels = rules::kReels;
		return;
	}
	if (person.stance != Stance::Standing || person.mind.going) {
		return;
	}
	std::vector<const Arsenal::Fall *> known;
	for (const Arsenal::Fall &fall : arsenal.falls) {
		if (std::ranges::contains(kFlinches, fall.clip) && fall.path.size() > 1) {
			known.push_back(&fall);
		}
	}
	if (known.empty()) {
		return;
	}
	const Arsenal::Fall &one = *known[std::min(static_cast<std::size_t>(chance(random) * static_cast<float>(known.size())), known.size() - 1)];
	const float end = static_cast<float>(one.path.size() - 1) / static_cast<float>(one.path.size());
	person.flinch = one.clip;
	person.flinched = 0;
	person.reels = end * end * one.seconds;
}

std::vector<Vector> throwPath(const Ground &ground, const Player &player) {
	constexpr int kEvery = 3, kMostSteps = 154;
	std::vector<Vector> out;
	if (player.throwing <= 0 || player.health <= 0 || (player.hands != Hands::Grenade && player.hands != Hands::OtherGrenade)) {
		return out;
	}
	Thrown one = leaving(player, 0);
	for (int i = 0; i < kMostSteps; ++i) {
		if (i % kEvery == 0) {
			out.push_back(one.position);
		}
		const Vector before = one.velocity;
		fly(ground, one);
		// Where it first meets something.
		if (one.velocity[0] != before[0] || one.velocity[2] != before[2]) {
			out.push_back(one.position);
			break;
		}
	}
	return out;
}

}  // namespace socom::sim
