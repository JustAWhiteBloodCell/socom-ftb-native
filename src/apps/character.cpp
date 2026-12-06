#include "character.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

struct Numbers {
	std::uint32_t still, forward, back, right, left;
};
// Standing still is 5 once the player has done anything; a mission begins with kFirstStill until then.
constexpr std::uint32_t kFirstStill = 4;
constexpr std::array<Numbers, 3> kNumbers{{{5, 12, 44, 42, 40}, {9, 34, 38, 37, 36}, {81, 83, 83, 84, 85}}};  // by stance
// Still, while the weapon is up after it was used. docs/re/animations.md
constexpr std::array<std::uint32_t, 3> kRaised{7, 221, 82};
// From a stance to the next one. Getting up is a clip backwards.
constexpr std::array<std::uint32_t, 3> kChanges{73, 74, 79};

// What is done standing still, by stance. Those of the second weapon are the shotgun's. Of changing weapons only the one crouching was seen.
constexpr std::array<std::uint32_t, 3> kReloads{129, 128, 136}, kReloadsSecond{137, 138, 139}, kThrows{142, 157, 158}, kSwaps{0, 191, 0};

constexpr std::uint32_t kBlow = 223, kStab = 222, kHelp = 410;
// docs/re/animations.md: with a launcher in the hands, crouching, and going down to lie (held at its end). Standing was not seen.
constexpr std::array<std::uint32_t, 3> kLaunchers{0, 175, 176};

}  // namespace

convert::Matrix turned(float yaw) {
	const float s = std::sin(yaw), c = std::cos(yaw);
	return {-c, 0, s, 0, 0, 1, 0, 0, -s, 0, -c, 0, 0, 0, 0, 1};
}

convert::Matrix tumbled(const sim::Thrown &one) {
	constexpr float kSpins = 12;  // radians a second
	const float x = one.velocity[0], z = one.velocity[2], speed = std::hypot(x, z);
	if (speed < 1) {
		return formats::node::kIdentity;
	}
	// About what is level and across its way.
	const float ax = z / speed, az = -x / speed, angle = kSpins * (sim::rules::kFuse - one.left), c = std::cos(angle), s = std::sin(angle), k = 1 - c;
	return {c + ax * ax * k, az * s, ax * az * k, 0, -az * s, c, ax * s, 0, ax * az * k, -ax * s, c + az * az * k, 0, 0, 0, 0, 1};
}

convert::Matrix pointed(const sim::Thrown &one) {
	const auto &v = one.velocity;
	const float all = std::hypot(v[0], v[1], v[2]), flat = std::hypot(v[0], v[2]);
	if (all < 1 || flat < 1e-3f) {
		return formats::node::kIdentity;
	}
	const sim::Vector x{v[0] / all, v[1] / all, v[2] / all}, z{-v[2] / flat, 0, v[0] / flat};
	const sim::Vector y{z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
	return {x[0], x[1], x[2], 0, y[0], y[1], y[2], 0, z[0], z[1], z[2], 0, 0, 0, 0, 1};
}

Character::Character(assets::Library &library, assets::Asset asset, std::optional<std::uint32_t> only) : library_(&library), asset_(std::move(asset)), motions_(asset_.pieces.size()), only_(only) {
	// A weapon points along x. What is on its barrel is a piece of its own, moved to its place.
	float farthest = 0;
	for (std::size_t i = 0; i < asset_.pieces.size(); ++i) {
		const assets::Piece &piece = asset_.pieces[i];
		if (!piece.carried || !piece.carried->held) {
			continue;
		}
		for (const formats::DrawList &list : piece.mesh.lists) {
			for (std::size_t k = 0; k < list.count; ++k) {
				const sim::Vector at = formats::position(piece.object, list, k);
				const float x = at[0] * piece.carried->place[0] + at[1] * piece.carried->place[4] + at[2] * piece.carried->place[8] + piece.carried->place[12];
				if (x > farthest) {
					farthest = x;
					barrel_ = {i, at};
				}
			}
		}
	}
}

std::uint32_t Character::chooseOver(const sim::Player &player, const std::array<float, 2> &aim) {
	if (player.health <= 0 || player.flinch != 0 || player.change > 0 || player.stance == sim::Stance::Prone || (aim[0] == 0 && aim[1] == 0)) {
		return 0;
	}
	return player.gun.reload > 0 ? (player.second ? 140 : 135) : player.threw > 0 ? 143 : player.swap > 0 ? 170 : 0;
}

Character::Choice Character::choose(const sim::Player &player, const std::array<float, 2> &aim) {
	if (player.health <= 0) {
		return {player.death != 0 ? player.death : kNumbers[static_cast<std::size_t>(sim::Stance::Prone)].still, false, 0};
	}
	if (player.flinch != 0) {
		return {player.flinch, false, 0};
	}
	const auto stance = static_cast<std::size_t>(player.stance);
	const bool prone = player.stance == sim::Stance::Prone;
	if (player.change > 0) {
		return {kChanges[stance], prone, 0};
	}
	// docs/re/animations.md: beside someone armed.
	if (player.acting == sim::Act::Strike || player.acting == sim::Act::Stab || player.acting == sim::Act::Heal) {
		return {player.acting == sim::Act::Strike ? kBlow : player.acting == sim::Act::Stab ? kStab : kHelp, false, 0};
	}
	// docs/re/weapons.md: laying a Claymore kneels. Which clip the game plays is not known, so it is the crouched still one.
	if (player.acting == sim::Act::Mine) {
		return {kNumbers[static_cast<std::size_t>(sim::Stance::Crouching)].still, false, 0};
	}
	const Numbers &numbers = kNumbers[stance];
	if (aim[0] == 0 && aim[1] == 0 && player.hands == sim::Hands::Launcher && kLaunchers[stance] != 0) {
		return {kLaunchers[stance], false, 0};
	}
	if (aim[0] == 0 && aim[1] == 0) {
		if (player.gun.reload > 0) {
			return {(player.second ? kReloadsSecond : kReloads)[stance], false, 0};
		}
		if (player.threw > 0) {
			return {kThrows[stance], false, 0};
		}
		if (player.swap > 0 && kSwaps[stance] != 0) {
			return {kSwaps[stance], false, 0};
		}
		if (player.gun.ready > 0 && (player.hands == sim::Hands::First || player.hands == sim::Hands::Second)) {
			return {kRaised[stance], false, 0};
		}
		return {numbers.still, false, 0};
	}
	const bool aside = aim[1] > 0 && aim[0] != 0 && !prone ? !player.backing : std::abs(aim[0]) > std::abs(aim[1]);
	const bool back = !aside && aim[1] > 0;
	const float fade = prone ? convert::kFadeProne : back || player.velocity[1] > 1 ? convert::kFadeBack : convert::kFade;
	return {aside ? (aim[0] > 0 ? numbers.right : numbers.left) : back ? numbers.back : numbers.forward, back && prone, fade};
}

Character::Choice Character::first(Choice choice, bool &begun) {
	begun = begun || choice.number != kNumbers[static_cast<std::size_t>(sim::Stance::Standing)].still;
	if (!begun) {
		choice.number = kFirstStill;
	}
	return choice;
}

void Character::step(const sim::Player &player, const std::array<float, 2> &aim, float seconds) {
	const formats::Animations &animations = library_->animations();
	const Choice choice = only_ ? Choice{*only_, false, 0} : first(choose(player, aim), begun_);
	if (!playing_ || playing_->number != choice.number || playing_->backwards != choice.backwards) {
		const auto clip = library_->clipOf(choice.number), blend = library_->blendOf(choice.number);
		if (clip || blend) {
			for (convert::Motion &motion : motions_) {
				convert::play(animations, motion, {!clip, clip ? *clip : *blend, choice.backwards}, choice.fade);
			}
		}
		playing_ = choice;
	}
	// Fades in and out as clips do. One that is begun before another is out takes its place.
	const std::uint32_t wanted = only_ ? 0 : chooseOver(player, aim);
	if (wanted != 0 && wanted != over_.number) {
		if (const auto clip = library_->clipOf(wanted)) {
			over_ = {wanted, *clip, 0, over_.share, false};
		}
	}
	over_.ends = wanted == 0 && over_.number != 0;
	over_.since += seconds;
	const float fade = over_.number != 0 ? std::max(animations.clips[over_.clip].fade, seconds) : 1;
	over_.share = std::clamp(over_.share + (over_.ends ? -seconds : seconds) / fade, 0.0f, over_.number != 0 ? 1.0f : 0.0f);
	if (over_.ends && over_.share <= 0) {
		over_ = {};
	}
	const auto length = [](const std::array<float, 2> &v) { return std::hypot(v[0], v[1]); };
	const float off = std::max(std::abs(player.velocity[0] - aim[0]), std::abs(player.velocity[1] - aim[1]));
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		if (asset_.pieces[i].skeleton) {
			convert::step(animations, *asset_.pieces[i].skeleton, motions_[i], {length(player.velocity), length(aim), off}, seconds);
		}
	}
}

convert::LocalPose Character::shown(std::size_t piece) const {
	const convert::LocalPose &first = motions_[piece].shown;
	if (over_.share <= 0 || !asset_.pieces[piece].skeleton) {
		return first;
	}
	return convert::over(first, convert::after(library_->animations(), *asset_.pieces[piece].skeleton, {}, over_.clip, over_.since), over_.share);
}

Character::Posed Character::standing(const assets::Asset &asset, std::vector<std::vector<convert::Matrix>> bones, const sim::Player &player, std::vector<convert::Matrix> carried) {
	// With its bones, so that it is lit as it stands in the world.
	const convert::Matrix turn = turned(player.yaw);
	for (std::vector<convert::Matrix> &piece : bones) {
		for (convert::Matrix &bone : piece) {
			bone = formats::node::multiply(bone, turn);
		}
	}
	for (convert::Matrix &place : carried) {
		place = formats::node::multiply(place, turn);
	}
	// Not with the bones: weights do not add up to 1, so each vertex would be moved by another share of the way.
	return {assets::palette(asset, bones, carried), player.position, Posed{}.reach};
}

std::optional<float> Character::hips() const {
	constexpr std::size_t kHips = 2;
	if (motions_.empty() || motions_.front().shown.nodes.size() <= kHips || !motions_.front().shown.nodes[kHips].moved) {
		return std::nullopt;
	}
	return motions_.front().shown.nodes[kHips].position[1];
}

std::optional<Character::Muzzle> Character::muzzle(const sim::Player &player) const {
	if (!barrel_) {
		return std::nullopt;
	}
	const convert::Matrix place = formats::node::multiply(assets::carriedPlaces(asset_, shown(0))[barrel_->first], turned(player.yaw));
	const sim::Vector &p = barrel_->second;
	Muzzle out;
	for (std::size_t axis = 0; axis < 3; ++axis) {
		out.at[axis] = p[0] * place[axis] + p[1] * place[4 + axis] + p[2] * place[8 + axis] + place[12 + axis] + player.position[axis];
		out.way[axis] = place[axis];
	}
	return out;
}

Character::Posed Character::posed(const sim::Player &player) const {
	std::vector<std::vector<convert::Matrix>> bones;
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		bones.push_back(asset_.pieces[i].skeleton ? convert::matrices(*asset_.pieces[i].skeleton, shown(i)) : std::vector<convert::Matrix>{});
	}
	return standing(asset_, std::move(bones), player, motions_.empty() ? std::vector<convert::Matrix>{} : assets::carriedPlaces(asset_, shown(0)));
}

Character::Posed Character::posed(const sim::Player &player, const Character &from, float share) const {
	if (share >= 1 || from.motions_.size() != motions_.size()) {
		return posed(player);
	}
	std::vector<std::vector<convert::Matrix>> bones;
	std::vector<convert::Matrix> carried;
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		const auto &skeleton = asset_.pieces[i].skeleton;
		const convert::LocalPose pose = skeleton ? convert::fade(from.shown(i), shown(i), share) : convert::LocalPose{};
		bones.push_back(skeleton ? convert::matrices(*skeleton, pose) : std::vector<convert::Matrix>{});
		if (i == 0) {
			carried = assets::carriedPlaces(asset_, pose);
		}
	}
	return standing(asset_, std::move(bones), player, std::move(carried));
}

Character::Posed Character::after(const sim::Player &player, std::uint32_t number, float seconds, std::optional<float> left, std::uint32_t before) const {
	constexpr float kEnd = 60;  // longer than any
	const auto clip = library_->clipOf(number), first = before != 0 ? library_->clipOf(before) : std::nullopt;
	if (!clip) {
		return posed(player);
	}
	std::vector<std::vector<convert::Matrix>> bones;
	std::vector<convert::Matrix> carried;
	for (std::size_t i = 0; i < motions_.size(); ++i) {
		const auto &skeleton = asset_.pieces[i].skeleton;
		const convert::LocalPose from = skeleton && first ? convert::after(library_->animations(), *skeleton, motions_[i].shown, *first, kEnd) : motions_[i].shown;
		convert::LocalPose pose = skeleton ? convert::after(library_->animations(), *skeleton, from, *clip, seconds) : convert::LocalPose{};
		if (skeleton && left && *left < convert::kFade) {
			pose = convert::fade(pose, motions_[i].shown, 1 - *left / convert::kFade);
		}
		bones.push_back(skeleton ? convert::matrices(*skeleton, pose) : std::vector<convert::Matrix>{});
		if (i == 0) {
			carried = assets::carriedPlaces(asset_, pose);
		}
	}
	return standing(asset_, std::move(bones), player, std::move(carried));
}

std::optional<std::size_t> firstOfPeople(const assets::Asset &asset) {
	std::optional<std::size_t> first;
	std::size_t count = 0;
	for (std::size_t i = 0; i < asset.pieces.size(); ++i) {
		const auto &lists = asset.pieces[i].mesh.lists;
		if (asset.pieces[i].skeleton && std::ranges::any_of(lists, [](const auto &list) { return !list.bones.empty(); })) {
			first = first ? first : std::optional(i);
			++count;
		}
	}
	return count >= 2 ? first : std::nullopt;
}

}  // namespace socom::apps
