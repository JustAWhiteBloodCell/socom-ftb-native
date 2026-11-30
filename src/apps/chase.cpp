#include "chase.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

constexpr float kScaleX = 1.571f, kScaleY = 2.7724f, kNear = 4;
constexpr float kFar = 20000;  // The game's is 1000, and it draws the sky with another.

constexpr float kOverDead = 45, kDown = -1.5f, kBody = 5;  // by eye

}  // namespace

Chase Chase::behind(const sim::Ground &ground, const sim::Player &player, float height) {
	// Over the dead, looking down on them.
	const bool dead = player.health <= 0;
	const sim::Vector wanted = dead ? sim::Vector{player.position[0], player.position[1] + kOverDead, player.position[2]} : sim::eyeOf(player, height);
	Chase out{{}, player.yaw, dead ? kDown : player.pitch};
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
		m[4 * k] = kScaleX * r[k];
		m[4 * k + 1] = -kScaleY * u[k];
		m[4 * k + 2] = kFar / (kFar - kNear) * f[k];
		m[4 * k + 3] = f[k];
	}
	const auto dot = [this](const std::array<float, 3> &a) { return a[0] * eye[0] + a[1] * eye[1] + a[2] * eye[2]; };
	m[12] = -kScaleX * dot(r);
	m[13] = kScaleY * dot(u);
	m[14] = -kFar / (kFar - kNear) * (dot(f) + kNear);
	m[15] = -dot(f);
	return m;
}

}  // namespace socom::apps
