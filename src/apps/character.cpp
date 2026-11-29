#include "character.h"

#include <algorithm>
#include <cmath>

namespace socom::apps {

namespace {

struct Numbers {
	std::uint32_t still, forward, back, right, left;
};
constexpr std::array<Numbers, 3> kNumbers{{{4, 12, 44, 42, 40}, {9, 34, 38, 37, 36}, {81, 83, 83, 84, 85}}};  // by stance
// From a stance to the next one. Getting up is a clip backwards.
constexpr std::array<std::uint32_t, 3> kChanges{73, 74, 79};

}  // namespace

Character::Choice Character::choose(const sim::Player &player, const std::array<float, 2> &aim) {
	const auto stance = static_cast<std::size_t>(player.stance);
	const bool prone = player.stance == sim::Stance::Prone;
	if (player.change > 0) {
		return {kChanges[stance], prone, 0};
	}
	const Numbers &numbers = kNumbers[stance];
	if (aim[0] == 0 && aim[1] == 0) {
		return {numbers.still, false, 0};
	}
	const bool aside = aim[1] > 0 && aim[0] != 0 && !prone ? !player.backing : std::abs(aim[0]) > std::abs(aim[1]);
	const bool back = !aside && aim[1] > 0;
	const float fade = prone ? convert::kFadeProne : back || player.velocity[1] > 1 ? convert::kFadeBack : convert::kFade;
	return {aside ? (aim[0] > 0 ? numbers.right : numbers.left) : back ? numbers.back : numbers.forward, back && prone, fade};
}

void Character::step(const sim::Player &player, const std::array<float, 2> &aim, float seconds) {
	const formats::Animations &animations = library_->animations();
	const Choice choice = choose(player, aim);
	if (!playing_ || playing_->number != choice.number || playing_->backwards != choice.backwards) {
		const auto clip = library_->clipOf(choice.number), blend = library_->blendOf(choice.number);
		if (clip || blend) {
			for (convert::Motion &motion : motions_) {
				convert::play(animations, motion, {!clip, clip ? *clip : *blend, choice.backwards}, choice.fade);
			}
		}
		playing_ = choice;
	}
	const auto length = [](const std::array<float, 2> &v) { return std::hypot(v[0], v[1]); };
	const float off = std::max(std::abs(player.velocity[0] - aim[0]), std::abs(player.velocity[1] - aim[1]));
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		if (asset_.pieces[i].skeleton) {
			convert::step(animations, *asset_.pieces[i].skeleton, motions_[i], {length(player.velocity), length(aim), off}, seconds);
		}
	}
}

convert::Model Character::model(const sim::Player &player) const {
	// Looks along -z in its own space. Moved with its bones, so that it is lit as it stands in the world.
	const float s = std::sin(player.yaw), c = std::cos(player.yaw);
	const convert::Matrix place{-c, 0, s, 0, 0, 1, 0, 0, -s, 0, -c, 0, player.position[0], player.position[1], player.position[2], 1};
	std::vector<std::vector<convert::Matrix>> bones;
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		bones.emplace_back();
		if (asset_.pieces[i].skeleton) {
			for (const convert::Matrix &bone : convert::matrices(*asset_.pieces[i].skeleton, motions_[i].shown)) {
				bones.back().push_back(formats::node::multiply(bone, place));
			}
		}
	}
	return assets::posed(asset_, bones);
}

}  // namespace socom::apps
