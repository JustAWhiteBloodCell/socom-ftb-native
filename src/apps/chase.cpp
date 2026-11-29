#include "chase.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

constexpr float kRight = 3.99f, kBack = 17.75f;
constexpr float kScaleX = 1.571f, kScaleY = 2.7724f, kNear = 4;
constexpr float kFar = 20000;  // The game's is 1000, and it draws the sky with another.
constexpr float kDegree = 0.0174533f;

// Where the eye is when it looks up or down, standing: the pitch, up from the feet, back. Measured once.
struct Point {
	float pitch, up, back;
};
constexpr std::array<Point, 5> kPoints{{{-70.6f * kDegree, 32.7f, -2.6f}, {-24 * kDegree, 26.0f, 11.8f}, {sim::rules::kPitchRest, 19.7f, kBack},
										{20 * kDegree, 13.5f, 16.5f}, {59.4f * kDegree, 6.9f, 9.8f}}};

}  // namespace

float Chase::height(sim::Stance stance) {
	constexpr std::array<float, 3> kHeights{19.7f, 13.25f, 9.0f};
	return kHeights[static_cast<std::size_t>(stance)];
}

Chase Chase::behind(const sim::Ground &ground, const sim::Player &player, float height) {
	std::size_t i = 1;
	while (i + 1 < kPoints.size() && player.pitch > kPoints[i].pitch) {
		++i;
	}
	const Point &a = kPoints[i - 1], &b = kPoints[i];
	const float part = std::clamp((player.pitch - a.pitch) / (b.pitch - a.pitch), 0.0f, 1.0f);
	const float up = a.up + (b.up - a.up) * part - kPoints[2].up + height, back = a.back + (b.back - a.back) * part;
	const float s = std::sin(player.yaw), c = std::cos(player.yaw);
	Chase out{{}, player.yaw, player.pitch};
	const sim::Vector head{player.position[0], player.position[1] + height, player.position[2]};
	const sim::Vector wanted{player.position[0] - c * kRight - s * back, player.position[1] + up, player.position[2] + s * kRight - c * back};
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
