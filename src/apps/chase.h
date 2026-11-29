#pragma once

#include "render/types.h"
#include "sim/simulation.h"

namespace socom::apps {

// docs/re/gameplay-camera.md: the camera behind a player.
struct Chase {
	sim::Vector eye{};
	float yaw = 0;
	float pitch = 0;

	// How high the camera is goes over to what a stance wants, so that a change of stance does not jump.
	static float height(sim::Stance stance);
	static Chase behind(const sim::Ground &ground, const sim::Player &player, float height);
	[[nodiscard]] render::Matrix matrix() const;
};

}  // namespace socom::apps
