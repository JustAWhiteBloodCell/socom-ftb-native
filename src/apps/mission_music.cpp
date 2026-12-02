#include "mission_music.h"

#include <algorithm>
#include <utility>

namespace socom::apps {

MissionMusic::MissionMusic(std::vector<Sequence> calm, std::vector<Sequence> fight) {
	for (auto &&[group, of] : {std::pair{&calm_, &calm}, {&fight_, &fight}}) {
		std::erase_if(*of, [](const Sequence &one) { return std::ranges::none_of(one, [](const auto &step) { return step.name != 0; }); });
		group->sequences = std::move(*of);
		group->weights.assign(group->sequences.size(), 1);
	}
}

const MissionMusic::Sequence *MissionMusic::pick(Group &group) {
	// What was picked is so much less likely the next time.
	constexpr float kAgain = 0.1F;
	float all = 0;
	for (const float weight : group.weights) {
		all += weight;
	}
	random_ = random_ * 1'664'525 + 1'013'904'223;
	float at = static_cast<float>(random_ >> 16) / 65536 * all;
	for (std::size_t i = 0; i < group.sequences.size(); ++i) {
		at -= group.weights[i];
		if (at < 0 || i + 1 == group.sequences.size()) {
			group.weights[i] *= kAgain;
			const float left = all - group.weights[i] * (1 / kAgain - 1);
			for (float &weight : group.weights) {
				weight /= left;
			}
			return &group.sequences[i];
		}
	}
	return nullptr;
}

MissionMusic::Asked MissionMusic::step(bool fight, bool playing, float seconds) {
	Asked out;
	if (fight != fighting_) {
		fighting_ = fight;
		out.fade = playing;
		now_ = nullptr;
		playing = false;
	}
	if (now_ == nullptr || step_ >= now_->size()) {
		now_ = pick(fight ? fight_ : calm_);
		step_ = 0;
		begun_ = false;
	}
	if (now_ == nullptr) {
		return out;
	}
	const auto &step = (*now_)[step_];
	if (!begun_) {
		begun_ = true;
		wait_ = step.wait;
		out.begin = step.name;
		return out;
	}
	wait_ -= seconds;
	if (wait_ <= 0 && (step.name == 0 || !playing)) {
		++step_;
		begun_ = false;
	}
	return out;
}

bool Danger::step(std::uint32_t fighting, std::uint32_t alert, float seconds) {
	constexpr std::uint64_t kEnough = 9;
	constexpr float kHold = 10;
	if ((fighting > 0 && on_) || 4ULL * fighting + alert >= kEnough) {
		on_ = true;
		hold_ = kHold;
	} else if (on_) {
		hold_ -= seconds;
		on_ = hold_ > 0;
	}
	return on_;
}

void MissionMusic::clear() {
	now_ = nullptr;
	fighting_ = false;
	for (Group *group : {&calm_, &fight_}) {
		group->weights.assign(group->sequences.size(), 1);
	}
}

}  // namespace socom::apps
