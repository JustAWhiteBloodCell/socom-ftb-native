#include "sim/simulation.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

#include "sim/rules.h"

namespace socom::sim {

namespace {

using Flat = std::array<float, 2>;

constexpr float kTurn = 6.28318530718f;
constexpr float kDegrees = 360 / kTurn;

// What the stick asks for, to the right and back.
Flat asked(const Input &input) {
	const Flat stick{sideways(input) ? deflection(input.stickX) : 0, deflection(input.stickY)};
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
Flat speedUp(const Rules &r, const Flat &now, const Flat &aim, float seconds) {
	const Flat missing{aim[0] - now[0], aim[1] - now[1]};
	const float much = length(missing);
	const float both = length(now) * length(aim);
	const float alike = both > 0 ? (now[0] * aim[0] + now[1] * aim[1]) / both : 0;
	const float gain = (r.gain * much + r.gainNear / std::max(much, 1e-3f) * (1 + alike) / 2) * seconds;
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

// A way along x and z on a slope: the part of it down the slope, and where that is.
struct OnSlope {
	Flat down{};
	float part = 0;
};
OnSlope onSlope(const Flat &way, const Vector &normal) {
	const float steep = std::sqrt(normal[0] * normal[0] + normal[2] * normal[2]);
	if (steep < 1e-4f) {
		return {};
	}
	const Flat down{normal[0] / steep, normal[2] / steep};
	return {down, way[0] * down[0] + way[1] * down[1]};
}

// The part of the speed that is left to someone who goes up.
float climbing(const Flat &way, const Vector &normal) {
	const float part = onSlope(way, normal).part, size = length(way);
	return part < 0 ? 1 - (1 - normal[1] * normal[1]) * (part / size) * (part / size) : 1;
}

// Turns a direction towards another by no more than an angle.
Vector turned(const Vector &from, const Vector &to, float most) {
	const float along = std::clamp(from[0] * to[0] + from[1] * to[1] + from[2] * to[2], -1.0f, 1.0f);
	const float angle = std::acos(along);
	if (angle <= most) {
		return to;
	}
	const float a = std::sin(angle - most) / std::sin(angle), b = std::sin(most) / std::sin(angle);
	return {from[0] * a + to[0] * b, from[1] * a + to[1] * b, from[2] * a + to[2] * b};
}

// As far along the slope as it is without: less along x and z.
Flat alongSlope(const Flat &way, const Vector &normal) {
	const OnSlope on = onSlope(way, normal);
	const float less = on.part * (1 - normal[1]);
	return {way[0] - on.down[0] * less, way[1] - on.down[1] * less};
}

// Which of two ways someone is going who goes both, and the part of the speed aside that this leaves them in a step.
float chooseWay(const Rules &r, Player &player, const Flat &way) {
	if (way == Flat{}) {
		return 1;
	}
	const float side = std::abs(way[0]), ahead = std::abs(way[1]);
	player.across = player.across ? ahead <= side * r.across : side > ahead * r.across;
	if (way[1] <= 0) {
		player.backing = false;
		return 1;
	}
	const float angle = fromAside(way), from = player.backing ? r.notBacking : r.backing;
	player.backing = angle > from;
	const rules::Speeds &speeds = r.speeds[of(player.stance)];
	return player.backing ? 1 - (1 - speeds.back / speeds.side) * (angle - from) / (90 - from) : 1;
}

// The part of the speed that is left to someone in water.
float wading(const Rules &r, const Ground &ground, const Vector &feet) {
	const auto water = ground.water(feet[0], feet[2], feet[1]);
	return water ? std::max(1 - r.wading * (*water - feet[1]), r.slowestWading) : 1;
}

bool tooSteep(const Ground::Support &support) { return support.face && support.normal[1] < rules::kGround; }

// Whether feet as high as the sphere would rest on a face, or lower, are on it.
bool onFace(const Ground::Support &face, float feet) { return feet <= face.feet + rules::kBody * (1 / face.normal[1] - 1) + 0.05f; }

// A wall ahead along the slide shortens it by the skin, and by more close to that wall (gameplay-collision.md, "Along a wall").
void reachAlong(const Ground &ground, Vector &position, const Vector &before, float wall) {
	const Flat slid{position[0] - before[0], position[2] - before[2]};
	const float length = std::sqrt(slid[0] * slid[0] + slid[1] * slid[1]);
	if (length <= 0) {
		return;
	}
	const Flat way{slid[0] / length, slid[1] / length};
	const auto ahead = ground.reach(before, way, length + rules::kLookAhead, wall - rules::kSkin, position);
	if (!ahead) {
		return;
	}
	constexpr float kSquare = 0.001f;
	const float taken = std::max(0.0f, std::min(length - rules::kSkin, ahead->along - (rules::kSkin / (ahead->across + kSquare) + kSquare)));
	position[0] = before[0] + way[0] * taken;
	position[2] = before[2] + way[1] * taken;
}

}  // namespace

Flat probeWall(const Ground &ground, const Vector &feet, const Flat &step, float reach) {
	const float length = std::hypot(step[0], step[1]);
	if (length <= 0) {
		return step;
	}
	const Vector from{feet[0], feet[1] + rules::kProbeHeight, feet[2]};
	const float ahead = 1 + reach / length;
	const Vector to{from[0] + step[0] * ahead, from[1], from[2] + step[1] * ahead};
	const auto hit = ground.met(from, to);
	if (!hit || hit->normal[1] >= rules::kProbeWall) {
		return step;
	}
	const float level = std::hypot(hit->normal[0], hit->normal[2]);
	if (level <= 0) {
		return step;
	}
	const Flat n{hit->normal[0] / level, hit->normal[2] / level};
	const float into = step[0] * n[0] + step[1] * n[1];
	return into < 0 ? Flat{step[0] - into * n[0], step[1] - into * n[1]} : step;
}

Vector slideAlong(const Ground &ground, const Vector &feet, const Flat &way, float wall) {
	Vector at = feet;
	at[0] += way[0];
	at[2] += way[1];
	constexpr int kTries = 4;
	bool met = false;
	for (int i = 0; i < kTries; ++i) {
		const auto move = ground.clear(at, wall, feet);
		if (move == Flat{}) {
			break;
		}
		met = true;
		at[0] += move[0];
		at[2] += move[1];
	}
	// Nearly head on, the wall leaves too little and the body stops (gameplay-collision.md, "Along a wall").
	if (met && length(Flat{at[0] - feet[0], at[2] - feet[2]}) < rules::kLeastAlong) {
		return feet;
	}
	if (met) {
		reachAlong(ground, at, feet, wall);
	}
	// Where walls come together nobody gets in, or is thrown out backwards. Who was in one already may be.
	const Flat moved{at[0] - feet[0], at[2] - feet[2]};
	constexpr float kIn = 0.1f;
	if ((length(moved) > 2 * length(way) + 0.5f || length(ground.clear(at, wall, feet)) > kIn) && length(ground.clear(feet, wall)) <= kIn) {
		return feet;
	}
	return at;
}

namespace {

// On the ground: along x and z, then up or down to what is there.
// A step is rolled up: the sphere rests on its edge, its feet in the air beside it, as the game has it. But only an edge lower than
// the middle of the sphere is rolled onto: a step of 5 is walked up, one of 6 is not (docs/re/gameplay-collision.md).
// Down a face too steep to stand on with the feet on its plane: then on what is under them, a face or where a body stands. Walls
// are met as by a body whose sphere rests on the face, so that the face itself is none.
void slideOnFace(const Ground &ground, Player &player, const Vector &normal, const Flat &way, float wall) {
	const float before = player.position[1];
	const float lift = rules::kBody * (1 / normal[1] - 1);
	player.position = slideAlong(ground, {player.position[0], before + lift, player.position[2]}, way, wall);
	const float x = player.position[0], z = player.position[2];
	const auto face = ground.face(x, z, before + rules::kClimb);
	const auto support = ground.support(x, z, before + rules::kClimb);
	if (support && !tooSteep(*support) && support->feet >= before - rules::kClimb && (!face || support->feet >= face->feet)) {
		player.position[1] = support->feet;
	} else if (face && face->feet >= before - rules::kClimb) {
		player.position[1] = face->feet;
	} else {
		player.grounded = false;
		player.fall = 0;
	}
}

void walk(const Ground &ground, Player &player, const Flat &way, float wall) {
	const float before = player.position[1];
	const Vector from = player.position;
	player.position = slideAlong(ground, player.position, way, wall);
	const auto support = ground.support(player.position[0], player.position[2], before + rules::kClimb);
	if (support && support->feet + rules::kBody * (1 - support->normal[1]) >= before + rules::kBody) {
		player.position = from;
		return;
	}
	if (support && support->feet >= before - rules::kClimb) {
		player.position[1] = support->feet;
		return;
	}
	player.grounded = false;
	player.fall = 0;
}

}  // namespace

// Going up what is too steep soon stops, going down or across does not.
Flat slideDown(float &slide, const Vector &n, const Flat &way, float frictionless) {
	const OnSlope on = onSlope(way, n);
	const float steep = std::sqrt(n[0] * n[0] + n[2] * n[2]);
	const float gain = rules::kGravity * (steep - (n[1] < frictionless ? 0 : rules::kFriction) * n[1]);
	const float going = std::max(on.part, -rules::kRunUp / (1 + slide) * rules::kStep);
	slide = std::min(slide + gain * rules::kStep, rules::kSlide);
	const float change = (going + slide * rules::kStep) * n[1] - on.part;
	return {way[0] + on.down[0] * change, way[1] + on.down[1] * change};
}

namespace {

void fallDown(const Ground &ground, Player &player, const Flat &way, float wall, bool feetOnFace) {
	// Fireteam Bravo 1's lands on a face too steep to stand on too, where the sphere would rest on it or lower, before any wall pushes
	// it, and slides down it with the feet on its plane.
	if (feetOnFace) {
		const float y = player.position[1], next = y + (player.fall - rules::kGravity * rules::kStep) * rules::kStep;
		const auto face = ground.face(player.position[0], player.position[2], y + 0.01f);
		const auto support = ground.support(player.position[0], player.position[2], y + 0.01f);
		if (face && face->normal[1] < rules::kGround && onFace(*face, next) && (!support || face->feet > support->feet)) {
			player.position[1] = face->feet;
			player.grounded = true;
			player.health = std::max(player.health - std::max(-player.fall - rules::kHurtsFrom, 0.0f) * rules::kHurtPerSpeed, 0.0f);
			player.fall = 0;
			player.slide = 0;
			return;
		}
	}
	player.position = slideAlong(ground, player.position, way, wall);
	player.slide = 0;
	const float from = player.position[1];
	// Over nothing it would go on for ever.
	player.fall = std::max(player.fall - rules::kGravity * rules::kStep, -rules::kFastest);
	const float to = std::max(from + player.fall * rules::kStep, -rules::kLowest);
	const auto support = ground.support(player.position[0], player.position[2], from + 0.01f);
	if (!support && !ground.under(player.position[0], player.position[2], from + 0.01f)) {
		// docs/re/gameplay-collision.md: over nothing at all the game puts them back where the mission began them, at once. Over a face
		// too steep to hold they fall, kept off it by the spheres that keep off walls, down to its foot: the game slides them down it.
		player.position = player.home;
		player.yaw = player.homeYaw;
		player.velocity = {};
		player.fall = 0;
		player.grounded = true;
		return;
	}
	player.position[1] = to;
	if (support && to <= support->feet) {
		player.position[1] = support->feet;
		player.grounded = true;
		player.health = std::max(player.health - std::max(-player.fall - rules::kHurtsFrom, 0.0f) * rules::kHurtPerSpeed, 0.0f);
		player.fall = 0;
	}
}

}  // namespace

float deflection(std::uint8_t byte) {
	const int off = static_cast<int>(byte) - 128;
	const int past = std::max(std::min(std::abs(off), 127) - rules::kDeadZone, 0);
	return static_cast<float>(off < 0 ? -past : past) / rules::kStickRange;
}

Flat wanted(const Rules &r, const Player &player, const Input &input) {
	const Flat way = asked(input);
	if (way == Flat{} || player.change > 0) {
		return {};
	}
	const rules::Speeds &speeds = r.speeds[of(player.stance)];
	const float most = speeds.side + ((way[1] > 0 ? speeds.back : speeds.forward) - speeds.side) * fromAside(way) / 90;
	const float speed = most * (input.lock ? r.locked : 1) * player.burden;
	if (player.stance == Stance::Prone) {
		return player.across ? Flat{way[0] * speed, 0} : Flat{0, way[1] * speed};
	}
	return {way[0] * speed, way[1] * speed};
}

float turnRate(const Rules &r, Stance stance, float deflection, float forward) {
	const float t = std::abs(deflection);
	const float still = r.turn[of(stance)] * std::min(r.stillLinear * t + r.stillFifth * t * t * t * t * t, r.stillMost);
	const float going = std::min(std::abs(forward), 1.0f);
	float rate = still;
	if (going > 0) {
		const float counts = t * rules::kStickRange;
		std::size_t i = 1;
		while (i + 1 < r.turnPoints.size() && counts > r.turnPoints[i].counts) {
			++i;
		}
		const rules::TurnPoint &a = r.turnPoints[i - 1], &b = r.turnPoints[i];
		const float part = std::min((counts - a.counts) / (b.counts - a.counts), 1.0f);
		// docs/re/gameplay-player.md: at half speed a stance turns by its share of standing's still rate, at full by turnMoving.
		const float half = (a.half + (b.half - a.half) * part) * r.turn[of(stance)] / r.turn[of(Stance::Standing)];
		const float full = (a.full + (b.full - a.full) * part) * r.turnMoving[of(stance)];
		rate = going < 0.5f ? still + (half - still) * going * 2 : half + (full - half) * (going * 2 - 1);
	}
	return deflection > 0 ? -rate : rate;
}

float eyeHeight(Stance stance) { return rules::kEyeHeights[of(stance)]; }

float eyeHeight(const Player &player) {
	// docs/re/weapons.md: laying a Claymore kneels, and the view goes down as for crouching.
	if (player.acting == Act::Mine) {
		return eyeHeight(Stance::Crouching);
	}
	return eyeHeight(player.change > 0 ? player.next : player.stance);
}

float cameraHeight(const Rules &r, const Player &player) {
	if (player.change > 0 || player.stance != Stance::Crouching) {
		return eyeHeight(player);
	}
	const auto &kTable = r.crouchedMoving;
	const float speed = std::hypot(player.velocity[0], player.velocity[1]);
	for (std::size_t i = 1; i < kTable.size(); ++i) {
		if (speed <= kTable[i].speed) {
			const float part = (speed - kTable[i - 1].speed) / (kTable[i].speed - kTable[i - 1].speed);
			return kTable[i - 1].height + (kTable[i].height - kTable[i - 1].height) * part;
		}
	}
	return kTable.back().height;
}

float eyeBack(const Player &player) { return player.scope > 0 ? 0 : rules::kEyeBack; }

namespace {

// Up and back of the eye at a pitch, between the measured points.
std::pair<float, float> along(std::span<const rules::EyePoint> points, float pitch) {
	std::size_t i = 1;
	while (i + 1 < points.size() && pitch > points[i].pitch) {
		++i;
	}
	const rules::EyePoint &a = points[i - 1], &b = points[i];
	const float part = std::clamp((pitch - a.pitch) / (b.pitch - a.pitch), 0.0f, 1.0f);
	return {a.up + (b.up - a.up) * part, a.back + (b.back - a.back) * part};
}

// How much nearer the eye is at a height, between the given ones.
float nearerAt(std::span<const rules::EyeNearer> table, float height) {
	if (table.empty()) {
		return 0;
	}
	if (height <= table.front().height) {
		return table.front().nearer;
	}
	for (std::size_t i = 1; i < table.size(); ++i) {
		if (height <= table[i].height) {
			const float part = (height - table[i - 1].height) / (table[i].height - table[i - 1].height);
			return table[i - 1].nearer + (table[i].nearer - table[i - 1].nearer) * part;
		}
	}
	return table.back().nearer;
}

// The points are standing; another stance's height moves them by its difference from standing at rest, and nearer by the table.
Vector eyeAlong(std::span<const rules::EyePoint> points, std::span<const rules::EyeNearer> nearer, const Player &player, float height) {
	if (player.scope > 0) {
		return {player.position[0], player.position[1] + rules::kScopeFrom[of(player.change > 0 ? player.next : player.stance)], player.position[2]};
	}
	const auto [up, farther] = along(points, player.pitch);
	const float back = farther - nearerAt(nearer, height);
	const float rise = up - along(points, rules::kPitchRest).first + height;
	const float s = std::sin(player.yaw), c = std::cos(player.yaw);
	return {player.position[0] - c * rules::kEyeRight - s * back, player.position[1] + rise, player.position[2] + s * rules::kEyeRight - c * back};
}

}  // namespace

Vector eyeOf(const Player &player, float height) { return eyeAlong(rules::kEyePoints, {}, player, height); }

Vector viewOf(const Rules &r, const Player &player, float height) { return eyeAlong(r.eyePoints, r.eyeNearer, player, height); }

std::optional<Aimed> aimedAt(const Ground &ground, const Player &player, float farthest) {
	const float up = pitchOf(player);
	const Vector facing{std::sin(player.yaw) * std::cos(up), std::sin(up), std::cos(player.yaw) * std::cos(up)};
	const Vector eye = eyeOf(player, eyeHeight(player));
	const auto along = [&](float far) { return Vector{eye[0] + facing[0] * far, eye[1] + facing[1] * far, eye[2] + facing[2] * far}; };
	const auto struck = ground.struck(along(eyeBack(player)), along(eyeBack(player) + farthest));
	return struck ? std::optional(Aimed{along(eyeBack(player) + struck->part * farthest), struck->node}) : std::nullopt;
}

Vector standingAt(const Ground &ground, const Vector &place) {
	const auto under = ground.stand(place[0], place[2], place[1] + rules::kClimb);
	return {place[0], under ? under->feet : place[1], place[2]};
}

State start(const Ground &ground, const Vector &position, float yaw, Stance stance) {
	State state;
	Player &player = state.player;
	player.position = position;
	player.yaw = yaw;
	player.pitch = rules::kPitchRest;
	player.stance = player.next = stance;
	// The player's body is a sphere, at the start as when they walk: it may rest on an edge (re/gameplay-collision.md).
	if (const auto support = ground.support(position[0], position[2], position[1] + rules::kClimb)) {
		player.position[1] = support->feet;
		player.grounded = true;
	}
	player.home = player.position;
	player.homeYaw = yaw;
	return state;
}

State beginMission(const Ground &ground, const Vector &position, float yaw) { return start(ground, position, yaw, Stance::Crouching); }

bool sideways(const Input &input) { return input.strafe || input.twoSticks; }

float lookOf(std::int16_t value) { return static_cast<float>(value) * 0.01f / kDegrees; }

Input going(const Player &player, Input input) {
	if (zoomed(player) || (input.twoSticks && player.binoculars)) {
		input.stickX = input.stickY = 128;
	} else if (!input.twoSticks && player.freeLook) {
		input.stickY = 128;
	}
	return input;
}

Input beside(const Player &player, Input input) {
	if (player.gun.modeHeld >= rules::kModeHeld) {
		input.strafe = input.lock = input.stance = input.fire = input.reload = input.circle = false;
	}
	if (player.binoculars) {
		// They only look.
		input.strafe = input.lock = input.stance = input.fire = input.reload = input.freeLook = false;
	}
	if (player.acting != Act::None || player.health <= 0 || player.reels > 0) {
		input = Input{.twoSticks = input.twoSticks};
	}
	return input;
}

void noteAwake(const Rules &rules, State &state) {
	for (Person &person : state.people) {
		if (!rules.skipsFrom.empty() && !person.woke) {
			// The second update is skip frames after the first command; a team that command j made dormant, j at most skip,
			// keeps its start (animsets.md, Kinds of character).
			const Vector &a = person.position, &b = state.player.position;
			const float away = std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
			const auto skip = static_cast<std::uint64_t>(std::ranges::count_if(rules.skipsFrom, [&](float from) { return away >= from; }));
			if (state.firstComm == 0 || state.tick < state.firstComm + skip) {
				continue;
			}
		}
		person.woke = person.woke || !person.asleep;
	}
}

void step(const Ground &ground, const Rules &r, State &state, const Input &raw) {
	++state.tick;
	Player &player = state.player;
	const Input input = beside(player, raw);

	// A step of it with each press, and none when they are put away.
	const bool in = input.zoomIn && !player.heldZoom, out = input.zoomOut && !player.heldZoom;
	player.heldZoom = input.zoomIn || input.zoomOut;
	const int last = static_cast<int>(rules::kZooms.size()) - 1;
	player.zoom = player.binoculars ? static_cast<std::uint8_t>(std::clamp(player.zoom + (in ? 1 : 0) - (out ? 1 : 0), 0, last)) : std::uint8_t{0};

	if (player.change > 0) {
		player.change -= rules::kStep;
		if (player.change <= 0) {
			player.change = 0;
			player.stance = player.next;
		}
	}
	if (input.stance && !player.heldStance && player.change == 0 && player.grounded) {
		player.next = static_cast<Stance>((of(player.stance) + 1) % 3);
		player.change = r.stanceChange[of(player.stance)];
	}
	if (input.twoSticks) {
		player.freeLook = true;
	} else if (input.freeLook && !player.heldFreeLook && !player.binoculars) {
		player.freeLook = !player.freeLook;
		player.pitch = rules::kPitchRest;
	}
	player.heldStance = input.stance;
	player.heldFreeLook = input.freeLook;

	if (zoomed(player) && !input.twoSticks) {
		// As far aside as one turns usually, but slower.
		const float steady = input.lock ? rules::kSteadyAim : 1, up = -deflection(input.stickY);
		player.pitch = std::clamp(player.pitch + std::copysign(turnRate(r, Stance::Crouching, up, 0) / turnRate(r, Stance::Crouching, 1, 0), up) * rules::kScopePitch * steady / player.nearer * rules::kStep, r.pitchLow, r.pitchHigh);
	} else if (player.freeLook) {
		const float up = input.twoSticks ? lookOf(input.lookY) * (zoomed(player) && input.lock ? rules::kSteadyAim : 1) : -deflection(input.stickY) * r.pitchRate * rules::kStep;
		player.pitch = std::clamp(player.pitch + up, r.pitchLow, r.pitchHigh);
	}
	const Input moving = going(player, input);
	if (input.twoSticks) {
		player.yaw -= lookOf(input.lookX) * (zoomed(player) && input.lock ? rules::kSteadyAim : 1);
		player.yaw -= kTurn * std::floor(player.yaw / kTurn);
	} else if (zoomed(player)) {
		player.yaw += turnRate(r, player.stance, deflection(input.stickX), 0) * rules::kScopeTurn * (input.lock ? rules::kSteadyAim : 1) / player.nearer * rules::kStep;
		player.yaw -= kTurn * std::floor(player.yaw / kTurn);
	} else if (!input.strafe) {
		player.yaw += turnRate(r, player.stance, deflection(input.stickX), -deflection(moving.stickY)) * rules::kStep;
		player.yaw -= kTurn * std::floor(player.yaw / kTurn);
	}

	const float aside = chooseWay(r, player, asked(moving));
	Flat aim = wanted(r, player, moving);
	const float slower = aim == Flat{} ? 1 : wading(r, ground, player.position);
	aim = {aim[0] * slower, aim[1] * slower};
	if (!player.grounded) {
		const Flat world = toWorld(player.velocity, player.yaw);
		fallDown(ground, player, {world[0] * rules::kStep, world[1] * rules::kStep}, r.wall, r.feetOnFace);
		return;
	}
	const auto on = ground.support(player.position[0], player.position[2], player.position[1] + 0.01f);
	if (on && !tooSteep(*on)) {
		player.tilt = turned(player.tilt, on->normal, rules::kTilt * rules::kStep);
	}
	if (on && aim != Flat{} && !tooSteep(*on)) {
		const float left = climbing(toWorld(aim, player.yaw), player.tilt);
		aim = {aim[0] * left, aim[1] * left};
	}
	// Stopping is at once, and so is crawling.
	if (aim == Flat{} || player.stance == Stance::Prone) {
		player.velocity = aim;
	} else {
		player.velocity = speedUp(r, player.velocity, aim, rules::kStep);
		player.velocity[0] *= aside;
	}
	const Flat world = toWorld(player.velocity, player.yaw);
	Flat way{world[0] * rules::kStep, world[1] * rules::kStep};
	// Fireteam Bravo 1 goes by the face right under the feet, not by what the sphere of the body may rest on beside it.
	if (r.feetOnFace) {
		const auto face = ground.face(player.position[0], player.position[2], player.position[1] + 0.01f);
		if (face && face->normal[1] < rules::kGround && onFace(*face, player.position[1])) {
			slideOnFace(ground, player, face->normal, slideDown(player.slide, face->normal, way, r.frictionless), r.wall);
			return;
		}
	}
	if (on && tooSteep(*on)) {
		way = slideDown(player.slide, on->normal, way, r.frictionless);
	} else {
		player.slide = 0;
		if (way[0] == 0 && way[1] == 0) {
			return;  // Who stands still is not fitted to the ground.
		}
		if (on) {
			way = alongSlope(way, on->normal);
		}
	}
	// A step is never longer than the body, so nothing is passed through: rules::fits says that of every game's rules.
	walk(ground, player, way, r.wall);
}

}  // namespace socom::sim
