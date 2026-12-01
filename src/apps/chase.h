#pragma once

#include "render/types.h"
#include "sim/simulation.h"

namespace socom::apps {

// docs/re/gameplay-camera.md: the camera behind a player.
struct Chase {
	sim::Vector eye{};
	float yaw = 0;
	float pitch = 0;
	std::array<float, 2> scale{1.571f, 2.7724f};

	// height: of the eye, which goes over to what a stance wants, so that a change of stance does not jump.
	static Chase behind(const sim::Ground &ground, const sim::Player &player, float height);
	[[nodiscard]] render::Matrix matrix() const;
};

}  // namespace socom::apps
