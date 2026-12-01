#pragma once

#include <optional>

#include "convert/pose.h"

namespace socom::convert {

// docs/re/animations.md, how one animation changes to another.

// Times of a fade into a blend, in seconds. A fade into a clip takes the clip's own.
constexpr float kFade = 0.15f;       // also when a blend is far from the speed aimed at
constexpr float kFadeBack = 0.3f;    // going backwards before or after
constexpr float kFadeProne = 0.17f;
// How far off the speed aimed at is far, units a second on the worst axis.
constexpr float kFar = 10;

// What is played: a clip, or a blend by its place.
struct Animation {
	bool blend = false;
	std::size_t index = 0;
	bool backwards = false;
	bool operator==(const Animation &) const = default;
};

// What a character is doing. Plain data: all that the next step depends on.
struct Motion {
	std::optional<Animation> playing;
	float place = 0;     // in the turn of the clips, 0 to 1
	bool started = false;  // since the last step
	bool ended = false;    // a clip that does not repeat is at its end
	LocalPose shown;
	LocalPose from;      // what is faded from
	float elapsed = 0;   // of the fade
	float length = 0;
	bool eased = false;
};

struct Speed {
	float now = 0;
	float aimed = 0;
	float off = 0;  // how far now is from what is aimed at, on the worst axis
};

// Whether an animation starts over at its end.
[[nodiscard]] bool repeats(const formats::Animations &animations, const Animation &animation);

// Changes to an animation, fading from what is shown. Between two that repeat the place in the turn is kept.
// fade: of a blend. The animation is one of animations.
void play(const formats::Animations &animations, Motion &motion, const Animation &animation, float fade = kFade);

// What a clip that does not repeat shows, so long after it began, faded from a pose. clip: a place in the animations.
[[nodiscard]] LocalPose after(const formats::Animations &animations, const formats::Skeleton &skeleton, const LocalPose &from, std::size_t clip, float seconds);

// Goes on by a time and makes what is shown.
void step(const formats::Animations &animations, const formats::Skeleton &skeleton, Motion &motion, const Speed &speed, float seconds);

}  // namespace socom::convert
