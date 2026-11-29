#include "sim/simulation.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::sim {

namespace {

using Flat = std::array<float, 2>;

constexpr float kTurn = 6.28318530718f;
constexpr float kDegrees = 360 / kTurn;

// What the stick asks for, to the right and back.
Flat asked(const Input &input) {
	const Flat stick{input.strafe ? deflection(input.stickX) : 0, deflection(input.stickY)};
	const float squared = stick[0] * stick[0] + stick[1] * stick[1];
	if (squared <= rules::kLeastStick) {
		return {};
	}
	const float by = squared > 1 ? std::sqrt(squared) : 1;
	return {stick[0] / by, stick[1] / by};
}

// Of a way that is not zero, in degrees from aside.
float fromAside(const Flat &way) { return std::atan2(std::abs(way[1]), std::abs(way[0])) * kDegrees; }

float length(const Flat &v) { return std::sqrt(v[0] * v[0] + v[1] * v[1]); }
std::size_t of(Stance stance) { return static_cast<std::size_t>(stance); }

// Towards what is wanted: the gain is along what is missing.
Flat speedUp(const Flat &now, const Flat &aim, float seconds) {
	const Flat missing{aim[0] - now[0], aim[1] - now[1]};
	const float much = length(missing);
	const float both = length(now) * length(aim);
	const float alike = both > 0 ? (now[0] * aim[0] + now[1] * aim[1]) / both : 0;
	const float gain = (rules::kGain * much + rules::kGainNear / std::max(much, 1e-3f) * (1 + alike) / 2) * seconds;
	if (gain >= much) {
		return aim;
	}
	return {now[0] + missing[0] / much * gain, now[1] + missing[1] / much * gain};
}

// From the player's frame to x and z. They look along (sin yaw, cos yaw).
Flat toWorld(const Flat &own, float yaw) {
	const float s = std::sin(yaw), c = std::cos(yaw);
	return {-c * own[0] - s * own[1], s * own[0] - c * own[1]};
}

// The way along x and z that is left after what is uphill of it is slowed down.
Flat onSlope(const Flat &way, const Vector &normal) {
	const float steep = std::sqrt(normal[0] * normal[0] + normal[2] * normal[2]);
	if (steep < 1e-4f) {
		return way;
	}
	const Flat up{-normal[0] / steep, -normal[2] / steep};
	const float part = way[0] * up[0] + way[1] * up[1];
	if (part <= 0) {
		return way;
	}
	const float less = part * (1 - normal[1] * normal[1]);
	return {way[0] - up[0] * less, way[1] - up[1] * less};
}

// Which of two ways someone is going who goes both, and the part of the speed aside that this leaves them in a step.
float chooseWay(Player &player, const Flat &way) {
	if (way == Flat{}) {
		return 1;
	}
	const float side = std::abs(way[0]), ahead = std::abs(way[1]);
	player.across = player.across ? ahead <= side * rules::kAcross : side > ahead * rules::kAcross;
	if (way[1] <= 0) {
		player.backing = false;
		return 1;
	}
	const float angle = fromAside(way), from = player.backing ? rules::kNotBacking : rules::kBacking;
	player.backing = angle > from;
	const rules::Speeds &speeds = rules::kSpeeds[of(player.stance)];
	return player.backing ? 1 - (1 - speeds.back / speeds.side) * (angle - from) / (90 - from) : 1;
}

// The part of the speed that is left to someone in water.
float wading(const Ground &ground, const Vector &feet) {
	const auto water = ground.water(feet[0], feet[2], feet[1]);
	return water ? std::max(1 - rules::kWading * (*water - feet[1]), rules::kSlowestWading) : 1;
}

bool tooSteep(const Ground::Support &support) { return support.face && support.normal[1] < rules::kGround; }

// Moves along x and z by a short way, not into walls.
void moveAside(const Ground &ground, Player &player, const Flat &way) {
	player.position[0] += way[0];
	player.position[2] += way[1];
	constexpr int kTries = 4;
	for (int i = 0; i < kTries; ++i) {
		// Above what can be stepped on.
		const Vector middle{player.position[0], player.position[1] + rules::kClimb + rules::kBody, player.position[2]};
		const auto move = ground.clear(middle, rules::kWall);
		if (move[0] == 0 && move[1] == 0) {
			break;
		}
		player.position[0] += move[0];
		player.position[2] += move[1];
	}
}

// On the ground: along x and z, then up or down to what is there.
void walk(const Ground &ground, Player &player, const Flat &way) {
	const Vector before = player.position;
	moveAside(ground, player, way);
	const auto below = [&](Ground::Over over) { return ground.support(player.position[0], player.position[2], before[1] + rules::kClimb, over); };
	constexpr float kLittle = 0.02f;  // farther, so that it does not count as standing on it
	// What is too steep is like a wall: out of it, to where what is under it holds. Two of them may take several goes.
	const auto over = [&](const std::optional<Ground::Support> &on) {
		if (!on || !tooSteep(*on)) {
			return 0.0f;
		}
		const auto flat = below(Ground::Over::NothingSteep);
		return std::max(on->feet - (flat && flat->feet >= before[1] - rules::kClimb ? flat->feet : before[1]), 0.0f);
	};
	constexpr int kTries = 4;
	auto support = below(Ground::Over::Everything);
	for (int i = 0; i < kTries && over(support) > 0; ++i) {
		const Vector &n = support->normal;
		const float by = (over(support) + kLittle) * n[1] / (n[0] * n[0] + n[2] * n[2]);
		moveAside(ground, player, {n[0] * by, n[2] * by});
		support = below(Ground::Over::Everything);
	}
	const Flat moved{player.position[0] - before[0], player.position[2] - before[2]};
	// Nor may that throw anyone about.
	if (over(support) > 0 || length(moved) > 2 * length(way) + rules::kBody / 6) {
		player.position = before;
		support = below(Ground::Over::Everything);
	}
	if (support && support->feet >= before[1] - rules::kClimb) {
		player.position[1] = support->feet;
		return;
	}
	player.grounded = false;
	player.fall = 0;
}

void fallDown(const Ground &ground, Player &player, const Flat &way) {
	moveAside(ground, player, way);
	player.slide = 0;
	const float from = player.position[1];
	// Over nothing it would go on for ever.
	player.fall = std::max(player.fall - rules::kGravity * rules::kStep, -rules::kFastest);
	const float to = std::max(from + player.fall * rules::kStep, -rules::kLowest);
	const auto support = ground.support(player.position[0], player.position[2], from + 0.01f);
	player.position[1] = to;
	if (support && to <= support->feet) {
		player.position[1] = support->feet;
		player.grounded = true;
		player.fall = 0;
	}
}

}  // namespace

float deflection(std::uint8_t byte) {
	const int off = static_cast<int>(byte) - 128;
	const int past = std::max(std::min(std::abs(off), 127) - rules::kDeadZone, 0);
	return static_cast<float>(off < 0 ? -past : past) / rules::kStickRange;
}

Flat wanted(const Player &player, const Input &input) {
	const Flat way = asked(input);
	if (way == Flat{} || player.change > 0) {
		return {};
	}
	const rules::Speeds &speeds = rules::kSpeeds[of(player.stance)];
	const float most = speeds.side + ((way[1] > 0 ? speeds.back : speeds.forward) - speeds.side) * fromAside(way) / 90;
	const float speed = most * (input.lock ? rules::kLocked : 1);
	if (player.stance == Stance::Prone) {
		return player.across ? Flat{way[0] * speed, 0} : Flat{0, way[1] * speed};
	}
	return {way[0] * speed, way[1] * speed};
}

float turnRate(Stance stance, float deflection, float forward) {
	const float t = std::abs(deflection);
	const float still = rules::kTurn[of(stance)] * (0.64138f * t + 2.30563f * t * t * t * t * t);
	const float going = std::min(std::abs(forward), 1.0f);
	float rate = still;
	if (going > 0) {
		const float counts = t * rules::kStickRange;
		std::size_t i = 1;
		while (i + 1 < rules::kTurnPoints.size() && counts > rules::kTurnPoints[i].counts) {
			++i;
		}
		const rules::TurnPoint &a = rules::kTurnPoints[i - 1], &b = rules::kTurnPoints[i];
		const float part = std::min((counts - a.counts) / (b.counts - a.counts), 1.0f);
		const float half = (a.half + (b.half - a.half) * part) * rules::kTurnMoving[of(stance)];
		const float full = (a.full + (b.full - a.full) * part) * rules::kTurnMoving[of(stance)];
		rate = going < 0.5f ? still + (half - still) * going * 2 : half + (full - half) * (going * 2 - 1);
	}
	return deflection > 0 ? -rate : rate;
}

State start(const Ground &ground, const Vector &position, float yaw, Stance stance) {
	State state;
	Player &player = state.player;
	player.position = position;
	player.yaw = yaw;
	player.pitch = rules::kPitchRest;
	player.stance = player.next = stance;
	if (const auto support = ground.support(position[0], position[2], position[1] + rules::kClimb)) {
		player.position[1] = support->feet;
		player.grounded = true;
	}
	return state;
}

void step(const Ground &ground, State &state, const Input &input) {
	++state.tick;
	Player &player = state.player;

	if (player.change > 0) {
		player.change -= rules::kStep;
		if (player.change <= 0) {
			player.change = 0;
			player.stance = player.next;
		}
	}
	if (input.stance && !player.heldStance && player.change == 0 && player.grounded) {
		player.next = static_cast<Stance>((of(player.stance) + 1) % 3);
		player.change = rules::kStanceChange[of(player.stance)];
	}
	if (input.freeLook && !player.heldFreeLook) {
		player.freeLook = !player.freeLook;
		player.pitch = rules::kPitchRest;
	}
	player.heldStance = input.stance;
	player.heldFreeLook = input.freeLook;

	if (player.freeLook) {
		player.pitch = std::clamp(player.pitch - deflection(input.stickY) * rules::kPitchRate * rules::kStep, rules::kPitchLow, rules::kPitchHigh);
	}
	// Looking around, the stick's y is for that.
	Input moving = input;
	if (player.freeLook) {
		moving.stickY = 128;
	}
	if (!input.strafe) {
		player.yaw += turnRate(player.stance, deflection(input.stickX), -deflection(moving.stickY)) * rules::kStep;
		player.yaw -= kTurn * std::floor(player.yaw / kTurn);
	}

	const float aside = chooseWay(player, asked(moving));
	Flat aim = wanted(player, moving);
	const float slower = aim == Flat{} ? 1 : wading(ground, player.position);
	aim = {aim[0] * slower, aim[1] * slower};
	if (!player.grounded) {
		const Flat world = toWorld(player.velocity, player.yaw);
		fallDown(ground, player, {world[0] * rules::kStep, world[1] * rules::kStep});
		return;
	}
	// Stopping is at once, and so is crawling.
	if (aim == Flat{} || player.stance == Stance::Prone) {
		player.velocity = aim;
	} else {
		player.velocity = speedUp(player.velocity, aim, rules::kStep);
		player.velocity[0] *= aside;
	}
	const Flat world = toWorld(player.velocity, player.yaw);
	Flat way{world[0] * rules::kStep, world[1] * rules::kStep};
	const auto on = ground.support(player.position[0], player.position[2], player.position[1] + 0.01f);
	if (on && tooSteep(*on) && on->feet > player.position[1] - 0.5f) {
		// It slides, the player has no say.
		const float steep = std::sqrt(1 - on->normal[1] * on->normal[1]);
		player.slide = std::min(player.slide + rules::kGravity * on->normal[1] * steep * rules::kStep, rules::kSlide);
		const float flat = std::sqrt(on->normal[0] * on->normal[0] + on->normal[2] * on->normal[2]);
		way = {on->normal[0] / flat * player.slide * rules::kStep, on->normal[2] / flat * player.slide * rules::kStep};
	} else {
		player.slide = 0;
		if (way[0] == 0 && way[1] == 0) {
			return;  // Who stands still is not fitted to the ground.
		}
		if (on) {
			way = onSlope(way, on->normal);
		}
	}
	// A step is never longer than a third of the body, so nothing is passed through.
	static_assert(rules::kSlide * rules::kStep < rules::kBody / 3 && rules::kSpeeds[0].forward < rules::kSlide);
	walk(ground, player, way);
}

}  // namespace socom::sim
