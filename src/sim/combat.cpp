#include "sim/combat.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "sim/rules.h"

namespace socom::sim {

namespace {

constexpr float kDegree = rules::kHalfTurn / 180;
constexpr std::size_t kTeams = 4;

std::size_t of(Stance stance) { return static_cast<std::size_t>(stance); }

Vector plus(const Vector &a, const Vector &b, float times) { return {a[0] + b[0] * times, a[1] + b[1] * times, a[2] + b[2] * times}; }
Vector minus(const Vector &a, const Vector &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
float dot(const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float length(const Vector &a) { return std::sqrt(dot(a, a)); }
Vector scaled(const Vector &a, float to) { return {a[0] * to, a[1] * to, a[2] * to}; }
Vector cross(const Vector &a, const Vector &b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }

// From 0 to 1, without 1.
float chance(std::uint64_t &random) {
	random += 0x9E3779B97F4A7C15;
	std::uint64_t z = random;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
	z ^= z >> 31;
	return static_cast<float>(z >> 40) * 0x1p-24f;
}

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

// Whether someone can be hit or locked on to. In the game those who sleep are not there at all. What wakes people is not known, but
// nobody in sight this near was asleep.
bool there(const Player &player, const Person &person) {
	return person.health > 0 && (!person.asleep || length(minus(person.position, player.position)) <= rules::kAwake);
}

struct Met {
	float part = 1;  // of the line
	std::uint32_t who = kNobody;
	std::size_t where = 0;  // part of the body
};

// What a line meets first, of the ground and of those who can be hit.
Met firstOn(const Ground &ground, const State &state, const Vector &from, const Vector &to) {
	Met out{ground.open(from, to), kNobody, 0};
	const Vector way = minus(to, from);
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const Person &person = state.people[i];
		if (!there(state.player, person)) {
			continue;
		}
		for (const rules::Shape &shape : rules::kShapes) {
			const auto at = meets(from, way, person.position, shape);
			if (at && *at < out.part) {
				out = {*at, static_cast<std::uint32_t>(i), shape.part};
			}
		}
	}
	return out;
}

Vector chestOf(const Person &person) { return {person.position[0], person.position[1] + rules::kChest, person.position[2]}; }

const Arsenal::Body *bodyOf(const Arsenal &arsenal, const Person &person) {
	const auto found = arsenal.bodies.find(person.type);
	return found == arsenal.bodies.end() ? nullptr : &found->second;
}

// How far the way to someone is from where the player faces.
float offAxis(const Player &player, const Person &person) {
	const float bearing = std::atan2(person.position[0] - player.position[0], person.position[2] - player.position[2]);
	return std::abs(std::remainder(bearing - player.yaw, 2 * rules::kHalfTurn));
}

bool canBeLocked(const Ground &ground, const Arsenal &arsenal, const Player &player, const Person &person) {
	const Arsenal::Body *body = bodyOf(arsenal, person);
	if (body == nullptr || !body->hostile || person.restrained || !there(player, person)) {
		return false;
	}
	const Vector eye = eyeOf(player, eyeHeight(player)), chest = chestOf(person);
	if (length(minus(chest, eye)) > arsenal.weapon->lock) {
		return false;
	}
	const Vector head{player.position[0], player.position[1] + eyeHeight(player), player.position[2]};
	return ground.open(head, chest) >= 1;
}

void lock(const Ground &ground, const Arsenal &arsenal, State &state, const Input &input) {
	Player &player = state.player;
	if (!input.lock) {
		player.lockedOn = kNobody;
		return;
	}
	if (player.lockedOn < state.people.size() && !canBeLocked(ground, arsenal, player, state.people[player.lockedOn])) {
		player.lockedOn = kNobody;
	}
	if (player.lockedOn >= state.people.size()) {
		player.lockedOn = kNobody;
		float best = rules::kLockAngle;
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			const float off = offAxis(player, state.people[i]);
			if (off < best && canBeLocked(ground, arsenal, player, state.people[i])) {
				best = off;
				player.lockedOn = static_cast<std::uint32_t>(i);
			}
		}
		player.lockTurn = rules::kLockTurn;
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
	player.yaw += std::remainder(wanted - player.yaw, 2 * rules::kHalfTurn) * part;
	player.yaw -= 2 * rules::kHalfTurn * std::floor(player.yaw / (2 * rules::kHalfTurn));
}

void shoot(const Ground &ground, const Arsenal &arsenal, State &state) {
	Player &player = state.player;
	const formats::Firearm &weapon = *arsenal.weapon;
	const Vector eye = eyeOf(player, eyeHeight(player));
	const Vector facing{std::sin(player.yaw) * std::cos(player.pitch), std::sin(player.pitch), std::cos(player.yaw) * std::cos(player.pitch)};
	// From beside the player's head, along what the reticle is on.
	const Vector from = plus(eye, facing, rules::kEyeBack);
	Vector way = facing;
	if (player.lockedOn < state.people.size()) {
		const Vector to = minus(chestOf(state.people[player.lockedOn]), from);
		way = length(to) > 1e-3f ? scaled(to, 1 / length(to)) : facing;
	}

	// Anywhere in the cone, nearer its middle more often.
	const float off = std::tan(chance(state.random) * player.gun.cone / 2 * kDegree), turn = chance(state.random) * 2 * rules::kHalfTurn;
	Vector right = cross(way, {0, 1, 0});
	right = length(right) > 1e-3f ? scaled(right, 1 / length(right)) : Vector{1, 0, 0};
	const Vector up = cross(right, way);
	way = plus(plus(way, right, off * std::cos(turn)), up, off * std::sin(turn));
	way = scaled(way, 1 / length(way));

	const Vector end = plus(from, way, weapon.farthest);
	const Met met = firstOn(ground, state, from, end);
	const Vector hit = plus(from, minus(end, from), met.part);
	if (met.who != kNobody) {
		Person &person = state.people[met.who];
		if (const Arsenal::Body *body = bodyOf(arsenal, person)) {
			hurt(*body, person, met.where, pointsAt(arsenal, met.part * weapon.farthest));
		}
	}
	state.shots.push_back({from, hit, met.who});

	const formats::Firearm::Cone &cone = weapon.cones[of(player.stance)];
	player.gun.cone = std::max(player.gun.cone, std::min(player.gun.cone + cone.kick * cone.kick, cone.most));
	player.gun.settle = weapon.settle;
}

void load(Gun &gun, const formats::Firearm &weapon) {
	const auto more = static_cast<std::uint16_t>(std::min<int>(weapon.rounds - std::min(gun.rounds, weapon.rounds), gun.reserve));
	gun.rounds = static_cast<std::uint16_t>(gun.rounds + more);
	gun.reserve = static_cast<std::uint16_t>(gun.reserve - more);
	gun.reload = rules::kReload;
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

// How much of what opens the cone is going on, 0 to 1.
float unsteadiness(const Player &player, const Input &input) {
	const float x = deflection(input.stickX), y = player.freeLook ? 0 : deflection(input.stickY);
	const float going = std::min(std::hypot(input.strafe ? x : 0, y), 1.0f) * (input.lock ? rules::kLocked : 1);
	const float turning = input.strafe || player.lockedOn != kNobody ? 0 : (std::abs(x) - rules::kSteadyTurn) / (1 - rules::kSteadyTurn);
	return std::max(going, turning);
}

void steady(const formats::Firearm &weapon, Player &player, const Input &input) {
	const formats::Firearm::Cone &cone = weapon.cones[of(player.stance)];
	Gun &gun = player.gun;
	if (const float off = unsteadiness(player, input); off > 0) {
		const float most = rules::kRestingCone * cone.most;
		gun.cone = std::max(gun.cone, std::min(gun.cone + rules::kConeGrowth * off * rules::kStep, most));
		gun.settle = weapon.settle;
	} else if (gun.settle > 0) {
		gun.settle = std::max(gun.settle - rules::kStep, 0.0f);
	} else {
		gun.cone -= cone.recovery * rules::kStep;
	}
	gun.cone = std::max(gun.cone, rules::kRestingCone * cone.base);
}

}  // namespace

Arsenal arsenal(const formats::Characters &characters, const formats::Firearms &firearms) {
	Arsenal out;
	for (std::size_t i = 0; i < characters.types.size(); ++i) {
		const formats::Characters::Type &type = characters.types[i];
		out.bodies.try_emplace(type.name, Arsenal::Body{type.whole, type.armour, i >= kTeams && !type.items.empty()});
	}
	if (!characters.types.empty() && !characters.types.front().items.empty()) {
		const auto found = std::ranges::find(firearms.weapons, characters.types.front().items.front(), &formats::Firearm::name);
		if (found != firearms.weapons.end() && found->ammunition < firearms.ammunition.size() && found->interval > 0) {
			out.weapon = *found;
			out.damage = rules::kDamage * found->damage * firearms.ammunition[found->ammunition].damage;
		}
	}
	return out;
}

void arm(const Arsenal &arsenal, State &state) {
	if (arsenal.weapon) {
		const formats::Firearm &weapon = *arsenal.weapon;
		const int all = weapon.magazines * weapon.rounds;
		state.player.gun = {};
		state.player.gun.rounds = weapon.rounds;
		state.player.gun.mode = firstMode(weapon.modes);
		state.player.gun.reserve = static_cast<std::uint16_t>(std::clamp(all - weapon.rounds, 0, 0xFFFF));
		state.player.gun.cone = rules::kRestingCone * weapon.cones[of(state.player.stance)].base;
	}
	for (Person &person : state.people) {
		if (const Arsenal::Body *body = bodyOf(arsenal, person)) {
			person.parts = body->whole;
			person.armour = body->armour;
		}
	}
}

float pointsAt(const Arsenal &arsenal, float distance) {
	const float near = arsenal.weapon->effective, far = arsenal.weapon->farthest;
	if (distance > far) {
		return 0;
	}
	if (distance <= near) {
		return arsenal.damage;
	}
	return arsenal.damage * (1 - (distance * distance - near * near) / (far * far - near * near));
}

void hurt(const Arsenal::Body &body, Person &person, std::size_t part, float points) {
	const float stopped = std::min(points, person.armour[part] * rules::kArmour);
	person.armour[part] -= stopped;
	points -= stopped;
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

void step(const Ground &ground, const Arsenal &arsenal, State &state, const Input &input) {
	state.shots.clear();
	Player &player = state.player;
	Gun &gun = player.gun;
	const bool pressed = input.fire && !gun.heldFire;
	gun.heldFire = input.fire;
	if (!arsenal.weapon || player.health <= 0) {
		return;
	}
	const formats::Firearm &weapon = *arsenal.weapon;
	lock(ground, arsenal, state, input);

	gun.wait = std::max(gun.wait - rules::kStep, 0.0f);
	gun.ready = std::max(gun.ready - rules::kStep, 0.0f);
	gun.reload = std::max(gun.reload - rules::kStep, 0.0f);
	steady(weapon, player, input);

	// Once for each time that it is held.
	const float held = input.reload ? std::min(gun.reloadHeld + rules::kStep, rules::kReloadHeld) : 0;
	if (held >= rules::kReloadHeld && gun.reloadHeld < rules::kReloadHeld && gun.rounds < weapon.rounds && gun.reserve > 0) {
		load(gun, weapon);
		gun.ready = rules::kReady;
	}
	gun.reloadHeld = held;

	if (input.mode) {
		gun.modeHeld = std::min(gun.modeHeld + rules::kStep, rules::kModeHeld);
	} else {
		if (gun.modeHeld > 0 && gun.modeHeld < rules::kModeHeld) {
			gun.mode = modeAfter(weapon.modes, gun.mode);
		}
		gun.modeHeld = 0;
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
		shoot(ground, arsenal, state);
		--gun.rounds;
		gun.burst = gun.burst == kEndless ? gun.burst : static_cast<std::uint8_t>(gun.burst - 1);
		gun.wait = weapon.interval;
		gun.ready = rules::kReady;
	}
	if (gun.rounds == 0 && gun.reserve > 0) {
		load(gun, weapon);
	}
}

}  // namespace socom::sim
