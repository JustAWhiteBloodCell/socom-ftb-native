#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "formats/sound_list.h"

namespace socom::apps {

// Which music is played in a mission, and when. Only names it, so that it can be tested: who plays it is Sounds. docs/re/sound-list.md
class MissionMusic {
public:
	using Sequence = std::vector<formats::ListedSound::Step>;
	// What has no steps is left out.
	MissionMusic(std::vector<Sequence> calm, std::vector<Sequence> fight);

	struct Asked {
		std::uint32_t begin = 0;  // what is to be played now, or 0
		bool fade = false;        // what plays is to end
	};
	// Goes on by some time. playing: whether what was begun last still plays.
	[[nodiscard]] Asked step(bool fight, bool playing, float seconds);
	// As of a state that is loaded.
	void clear();

private:
	struct Group {
		std::vector<Sequence> sequences;
		std::vector<float> weights;
	};
	[[nodiscard]] const Sequence *pick(Group &group);

	Group calm_, fight_;
	bool fighting_ = false;
	const Sequence *now_ = nullptr;
	std::size_t step_ = 0;
	bool begun_ = false;  // the step
	float wait_ = 0;
	std::uint32_t random_ = 1;
};

}  // namespace socom::apps
