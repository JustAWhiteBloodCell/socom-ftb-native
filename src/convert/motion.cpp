#include "convert/motion.h"

#include <algorithm>
#include <cmath>

namespace socom::convert {

namespace {

std::vector<Share> sharesOf(const formats::Animations &animations, const Animation &animation, float aimed) {
	return animation.blend ? mix(animations, animations.blends[animation.index], aimed) : std::vector<Share>{{&animations.clips[animation.index], 1}};
}

// Where a clip that does not repeat ends: at its last frame.
float endOf(const formats::Clip &clip) { return static_cast<float>(clip.frames - 1) / static_cast<float>(clip.frames); }

// Slow at both ends.
float ease(float x) { return x < 0.5f ? 2 * x * x : 1 - 2 * (1 - x) * (1 - x); }

float turns(const formats::Animations &animations, const Animation &animation, std::span<const Share> shares, float speed) {
	if (animation.blend) {
		return turnsPerSecond(shares, std::min(speed, animations.blends[animation.index].parts.back().highest));
	}
	const formats::Clip &clip = animations.clips[animation.index];
	// As measured: one that does not repeat is faster by the frame it does not have to go back over.
	return clip.repeats || clip.frames < 2 ? 1 / clip.seconds : 1 / (endOf(clip) * clip.seconds);
}

}  // namespace

bool repeats(const formats::Animations &animations, const Animation &animation) {
	return animation.blend || animations.clips[animation.index].repeats;
}

void play(const formats::Animations &animations, Motion &motion, const Animation &animation, float fade) {
	const bool goesOn = repeats(animations, animation);
	if (!goesOn) {
		motion.place = animation.backwards ? endOf(animations.clips[animation.index]) : 0;
	} else if (!motion.playing || !repeats(animations, *motion.playing)) {
		motion.place = 0;
	}
	motion.from = motion.shown;
	motion.elapsed = 0;
	motion.length = animation.blend ? fade : animations.clips[animation.index].fade;
	motion.eased = !animation.blend;
	motion.playing = animation;
	motion.started = true;
	motion.ended = false;
}

LocalPose after(const formats::Animations &animations, const formats::Skeleton &skeleton, const LocalPose &from, std::size_t clip, float seconds) {
	const formats::Clip &one = animations.clips[clip];
	const std::array<Share, 1> shares{{{&one, 1}}};
	const float end = one.frames > 0 ? endOf(one) : 0;
	const float place = one.frames < 2 || one.seconds <= 0 ? end : one.repeats ? std::fmod(seconds / one.seconds, 1.0f) : std::min(seconds / (end * one.seconds), end);
	return fade(from, localPose(skeleton, shares, place), one.fade > 0 ? ease(std::min(seconds / one.fade, 1.0f)) : 1);
}

void step(const formats::Animations &animations, const formats::Skeleton &skeleton, Motion &motion, const Speed &speed, float seconds) {
	if (!motion.playing) {
		return;
	}
	const Animation &animation = *motion.playing;
	const auto shares = sharesOf(animations, animation, speed.aimed);
	if (animation.blend && !motion.started && speed.off >= kFar) {
		motion.from = motion.shown;
		motion.elapsed = 0;
		motion.length = kFade;
	}
	motion.elapsed = std::min(motion.elapsed + seconds, motion.length);
	const bool goesOn = repeats(animations, animation);
	// One that does not repeat shows its first frame first.
	if (goesOn || !motion.started) {
		const float way = turns(animations, animation, shares, speed.now) * seconds;
		motion.place += animation.backwards ? -way : way;
	}
	if (goesOn) {
		motion.place -= std::floor(motion.place);
	} else {
		const float end = endOf(animations.clips[animation.index]);
		motion.place = std::clamp(motion.place, 0.0f, end);
		motion.ended = motion.place == (animation.backwards ? 0.0f : end);
	}
	motion.started = false;
	const float x = motion.length > 0 ? motion.elapsed / motion.length : 1;
	motion.shown = fade(motion.from, localPose(skeleton, shares, motion.place), motion.eased ? ease(x) : x);
}

}  // namespace socom::convert
