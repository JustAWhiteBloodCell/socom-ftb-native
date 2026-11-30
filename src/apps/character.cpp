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

// What is done standing still, by stance. Those of the second weapon are the shotgun's. Of changing weapons only the one crouching was seen.
constexpr std::array<std::uint32_t, 3> kReloads{129, 128, 136}, kReloadsSecond{137, 138, 139}, kThrows{142, 157, 158}, kSwaps{0, 191, 0};

}  // namespace

Character::Choice Character::choose(const sim::Player &player, const std::array<float, 2> &aim) {
	if (player.health <= 0) {
		// As others who are dead, until it is known which clips the game has for it.
		return {kNumbers[static_cast<std::size_t>(sim::Stance::Prone)].still, false, 0};
	}
	const auto stance = static_cast<std::size_t>(player.stance);
	const bool prone = player.stance == sim::Stance::Prone;
	if (player.change > 0) {
		return {kChanges[stance], prone, 0};
	}
	const Numbers &numbers = kNumbers[stance];
	if (aim[0] == 0 && aim[1] == 0) {
		// The game plays these on one who moves too, but how they are mixed then is not known.
		if (player.gun.reload > 0) {
			return {(player.second ? kReloadsSecond : kReloads)[stance], false, 0};
		}
		if (player.threw > 0) {
			return {kThrows[stance], false, 0};
		}
		if (player.swap > 0 && kSwaps[stance] != 0) {
			return {kSwaps[stance], false, 0};
		}
		return {numbers.still, false, 0};
	}
	const bool aside = aim[1] > 0 && aim[0] != 0 && !prone ? !player.backing : std::abs(aim[0]) > std::abs(aim[1]);
	const bool back = !aside && aim[1] > 0;
	const float fade = prone ? convert::kFadeProne : back || player.velocity[1] > 1 ? convert::kFadeBack : convert::kFade;
	return {aside ? (aim[0] > 0 ? numbers.right : numbers.left) : back ? numbers.back : numbers.forward, back && prone, fade};
}

void Character::step(const sim::Player &player, const std::array<float, 2> &aim, float seconds) {
	const formats::Animations &animations = library_->animations();
	const Choice choice = only_ ? Choice{*only_, false, 0} : choose(player, aim);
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

convert::Model Character::standing(const assets::Asset &asset, std::vector<std::vector<convert::Matrix>> bones, const sim::Player &player, std::vector<convert::Matrix> carried) {
	// Looks along -z in its own space. Turned with its bones, so that it is lit as it stands in the world.
	const float s = std::sin(player.yaw), c = std::cos(player.yaw);
	const convert::Matrix turn{-c, 0, s, 0, 0, 1, 0, 0, -s, 0, -c, 0, 0, 0, 0, 1};
	for (std::vector<convert::Matrix> &piece : bones) {
		for (convert::Matrix &bone : piece) {
			bone = formats::node::multiply(bone, turn);
		}
	}
	for (convert::Matrix &place : carried) {
		place = formats::node::multiply(place, turn);
	}
	convert::Model model = assets::posed(asset, bones, carried);
	// Not with the bones: weights do not add up to 1, so each vertex would be moved by another share of the way.
	for (convert::Model::Vertex &vertex : model.vertices) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			vertex.position[axis] += player.position[axis];
		}
	}
	return model;
}

convert::Model Character::model(const sim::Player &player) const {
	std::vector<std::vector<convert::Matrix>> bones;
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		bones.push_back(asset_.pieces[i].skeleton ? convert::matrices(*asset_.pieces[i].skeleton, motions_[i].shown) : std::vector<convert::Matrix>{});
	}
	return standing(asset_, std::move(bones), player, motions_.empty() ? std::vector<convert::Matrix>{} : assets::carriedPlaces(asset_, motions_.front().shown));
}

}  // namespace socom::apps
