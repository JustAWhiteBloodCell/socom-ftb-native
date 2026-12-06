#include "chase.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

constexpr float kNear = 4;
constexpr float kFar = 20000;  // The game's is 1000, and it draws the sky with another.

constexpr float kOverDead = 45, kDown = -1.5f, kBody = 5;  // by eye
// docs/re/gameplay-camera.md: the eye it draws from stays so high over the ground, slid toward a point near the head, right, below the
// eye's height and behind (measured crouching, on flat ground).
constexpr float kAboveGround = 4.4f, kPivotBelow = 0.81f, kPivotBack = 5.0f;

}  // namespace

float withHips(float height, const sim::Player &player, std::optional<float> hips) {
	// docs/re/gameplay-camera.md: as in clips 4 and 5. Measured only going down, as the weapon is raised.
	constexpr float kStillHips = 11.3f;
	const bool still = player.stance == sim::Stance::Standing && player.change <= 0 && std::hypot(player.velocity[0], player.velocity[1]) < 1;
	return still && hips ? height + std::min(*hips - kStillHips, 0.0f) : height;
}

Chase Chase::behind(const sim::Ground &ground, const sim::Rules &rules, const sim::Player &player, float height, std::array<float, 2> seen) {
	if (player.binoculars && player.health > 0) {
		// Through them one looks from the head.
		const auto from = sim::rules::kLookedFrom[static_cast<std::size_t>(player.stance)];
		return {{player.position[0], player.position[1] + from, player.position[2]}, player.yaw, player.pitch, sim::rules::kZooms[std::min<std::size_t>(player.zoom, sim::rules::kZooms.size() - 1)]};
	}
	if (player.scope > 0 && player.health > 0) {
		const float upright = 1 / std::tan(sim::rules::kHalfView / std::max(player.nearer, 1.0f));
		return {sim::viewOf(rules, player, height), player.yaw, sim::pitchOf(player), {upright * 17 / 30, upright}};
	}
	// Over the dead, looking down on them.
	const bool dead = player.health <= 0;
	sim::Vector wanted = dead ? sim::Vector{player.position[0], player.position[1] + kOverDead, player.position[2]} : sim::viewOf(rules, player, height);
	if (!dead) {
		// Whether over the ground under it or under the feet the game counts was not seen, as they were level (ours: the ground).
		const auto under = ground.support(wanted[0], wanted[2], player.position[1] + height);
		const float lowest = (under ? under->feet : player.position[1]) + kAboveGround;
		const float s = std::sin(player.yaw), c = std::cos(player.yaw);
		const sim::Vector pivot{player.position[0] - s * kPivotBack, player.position[1] + height - kPivotBelow, player.position[2] - c * kPivotBack};
		if (wanted[1] < lowest && pivot[1] > wanted[1]) {
			const float part = std::min((lowest - wanted[1]) / (pivot[1] - wanted[1]), 1.0f);
			for (std::size_t k = 0; k < 3; ++k) {
				wanted[k] += (pivot[k] - wanted[k]) * part;
			}
		}
	}
	Chase out{{}, player.yaw, dead ? kDown : player.pitch, seen};
	const sim::Vector head{player.position[0], player.position[1] + (dead ? kBody : height), player.position[2]};
	// The game pulls it in at walls too, by a rule that is not known.
	const float open = ground.open(head, wanted);
	const float keep = open < 1 ? std::max(open - 0.1f, 0.05f) : 1;
	for (std::size_t k = 0; k < 3; ++k) {
		out.eye[k] = head[k] + (wanted[k] - head[k]) * keep;
	}
	return out;
}

render::Matrix Chase::matrix() const {
	const float s = std::sin(yaw), c = std::cos(yaw), sp = std::sin(pitch), cp = std::cos(pitch);
	const std::array<float, 3> f{s * cp, sp, c * cp}, r{-c, 0, s}, u{-s * sp, cp, -c * sp};
	render::Matrix m{};
	for (std::size_t k = 0; k < 3; ++k) {
		m[4 * k] = scale[0] * r[k];
		m[4 * k + 1] = -scale[1] * u[k];
		m[4 * k + 2] = kFar / (kFar - kNear) * f[k];
		m[4 * k + 3] = f[k];
	}
	const auto dot = [this](const std::array<float, 3> &a) { return a[0] * eye[0] + a[1] * eye[1] + a[2] * eye[2]; };
	m[12] = -scale[0] * dot(r);
	m[13] = scale[1] * dot(u);
	m[14] = -kFar / (kFar - kNear) * (dot(f) + kNear);
	m[15] = -dot(f);
	return m;
}

}  // namespace socom::apps
