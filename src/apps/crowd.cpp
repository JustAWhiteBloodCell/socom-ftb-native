#include "crowd.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

// The clips of someone who was restrained and lies, and of someone who surrendered, by their names.
constexpr std::uint32_t kRestrained = 326, kSurrendered = 202;
constexpr float kRuns = 30;  // faster than that they are shown running

enum class Pose { Standing, Lying, Restrained, Surrendered, Crouching, Running, Walking, Dying, Flinching };

Pose poseOf(const sim::Person &person, bool fall) {
	if (person.health <= 0) {
		// Until the next step, which is when it is known how they fall, they stand as they did.
		if (person.death != 0) {
			return Pose::Dying;
		}
		return !fall || person.stance == sim::Stance::Prone ? Pose::Lying : person.stance == sim::Stance::Crouching ? Pose::Crouching : Pose::Standing;
	}
	if (person.restrained || person.surrendered) {
		return person.restrained ? Pose::Restrained : Pose::Surrendered;
	}
	if (person.flinch != 0) {
		return Pose::Flinching;
	}
	if (person.mind.going) {
		return person.mind.speed > kRuns ? Pose::Running : Pose::Walking;
	}
	return person.stance == sim::Stance::Prone ? Pose::Lying : person.stance == sim::Stance::Crouching ? Pose::Crouching : Pose::Standing;
}

}  // namespace

std::vector<sim::Arsenal::Fall> falls(assets::Library &library) {
	constexpr std::uint32_t kRoot = 0x89ED856D;  // the node whose track says where a clip goes
	std::vector<sim::Arsenal::Fall> out;
	std::set<std::uint16_t> numbers;
	numbers.insert(sim::kFalls.begin(), sim::kFalls.end());
	numbers.insert(sim::kFallsOfHead.begin(), sim::kFallsOfHead.end());
	numbers.insert(sim::kFallsCrouching.begin(), sim::kFallsCrouching.end());
	numbers.insert(sim::kBlown.begin(), sim::kBlown.end());
	numbers.insert(sim::kBlownDown.begin(), sim::kBlownDown.end());
	numbers.insert(sim::kCowers);
	numbers.insert(sim::kCoughs);
	numbers.insert(sim::kTheirReloads.begin(), sim::kTheirReloads.end());
	numbers.insert(sim::kFlinches.begin(), sim::kFlinches.end());
	numbers.insert(sim::kFallsOfLimb.begin(), sim::kFallsOfLimb.end());
	for (const std::uint16_t number : numbers) {
		const auto clip = library.clipOf(number);
		if (!clip) {
			continue;
		}
		const formats::Clip &one = library.animations().clips[*clip];
		const auto track = std::ranges::find(one.tracks, kRoot, &formats::Track::bone);
		sim::Arsenal::Fall fall{number, one.seconds, {}};
		for (std::size_t i = 0; track != one.tracks.end() && i < track->positions.size(); ++i) {
			fall.path.push_back({track->positions[i][0] - track->positions[0][0], track->positions[i][2] - track->positions[0][2]});
		}
		out.push_back(std::move(fall));
	}
	return out;
}

Crowd::Crowd(assets::Library &library, std::string level) : library_(&library), level_(std::move(level)), fall_(library.clipOf(sim::kFalls.front()).has_value()) {}

std::vector<std::string> Crowd::gather(std::span<const sim::Person> people) {
	std::vector<std::string> out;
	for (const sim::Person &person : people) {
		if (!tried_.insert(person.type).second) {
			continue;
		}
		auto asset = library_->person(level_, person.type);
		if (asset) {
			types_.emplace(person.type, Character(*library_, std::move(*asset)));
		} else {
			out.push_back(asset.error().message);
		}
	}
	step(people, 0);
	return out;
}

void Crowd::step(std::span<const sim::Person> people, float seconds) {
	for (const sim::Person &person : people) {
		const auto found = types_.find(person.type);
		const Pose pose = poseOf(person, fall_);
		if (pose == Pose::Standing || pose == Pose::Dying || pose == Pose::Flinching || found == types_.end()) {
			continue;
		}
		auto &shown = pose == Pose::Lying ? lying_ : pose == Pose::Restrained ? restrained_ : pose == Pose::Surrendered ? surrendered_ : pose == Pose::Crouching ? crouching_ : pose == Pose::Running ? running_ : walking_;
		if (!shown.contains(person.type)) {
			assets::Asset asset = found->second.asset();
			asset.textures.clear();
			shown.emplace(person.type, Character(*library_, std::move(asset), pose == Pose::Restrained ? std::optional(kRestrained) : pose == Pose::Surrendered ? std::optional(kSurrendered) : std::nullopt));
		}
	}
	sim::Player prone;
	prone.stance = sim::Stance::Prone;
	for (auto *all : {&lying_, &restrained_, &surrendered_}) {
		for (auto &[type, character] : *all) {
			character.step(prone, {}, seconds);
		}
	}
	sim::Player low;
	low.stance = sim::Stance::Crouching;
	for (auto &[type, character] : crouching_) {
		character.step(low, {}, seconds);
	}
	sim::Player ahead;
	ahead.velocity = {0, -sim::rules::kSpeeds[0].forward};
	for (auto &[type, character] : running_) {
		character.step(ahead, ahead.velocity, seconds);
	}
	sim::Player slowly;
	slowly.velocity = {0, -sim::rules::kTheirWalk};
	for (auto &[type, character] : walking_) {
		character.step(slowly, slowly.velocity, seconds);
	}
	for (auto &[type, character] : types_) {
		character.step({}, {}, seconds);
	}
}

std::optional<Character::Muzzle> Crowd::muzzle(const sim::Person &person) const {
	const auto found = types_.find(person.type);
	if (found == types_.end()) {
		return std::nullopt;
	}
	sim::Player at;
	at.position = person.position;
	at.yaw = person.yaw;
	const auto low = crouching_.find(person.type);
	return (poseOf(person, fall_) == Pose::Crouching && low != crouching_.end() ? low : found)->second.muzzle(at);
}

bool Crowd::inSight(const sim::Person &person, const sim::Vector &eye, float yaw, float range) {
	constexpr float kWide = 20;  // more than any body
	const float x = person.position[0] - eye[0], y = person.position[1] - eye[1], z = person.position[2] - eye[2];
	return x * x + y * y + z * z <= range * range && x * std::sin(yaw) + z * std::cos(yaw) > -kWide;
}

std::vector<Crowd::Shown> Crowd::near(std::span<const sim::Person> people, const sim::Vector &eye, float yaw, float range) const {
	std::vector<Shown> out;
	for (const sim::Person &person : people) {
		const auto found = types_.find(person.type);
		if (found == types_.end() || !inSight(person, eye, yaw, range)) {
			continue;
		}
		const Pose pose = poseOf(person, fall_);
		const bool other = pose != Pose::Standing && pose != Pose::Dying && pose != Pose::Flinching;
		const auto &all = pose == Pose::Lying ? lying_ : pose == Pose::Restrained ? restrained_ : pose == Pose::Surrendered ? surrendered_ : pose == Pose::Crouching ? crouching_ : pose == Pose::Running ? running_ : walking_;
		const auto lying = all.find(person.type);
		if (other && lying == all.end()) {
			continue;
		}
		sim::Player at;
		at.position = person.position;
		at.yaw = person.yaw;
		if (pose == Pose::Flinching) {
			out.push_back({person.type, found->second.after(at, person.flinch, person.flinched, person.reels)});
			continue;
		}
		const auto low = crouching_.find(person.type);
		const Character &from = person.stance == sim::Stance::Crouching && low != crouching_.end() ? low->second : found->second;
		out.push_back({person.type, pose == Pose::Dying ? from.after(at, person.death, person.dying) : (other ? lying : found)->second.posed(at)});
	}
	return out;
}

}  // namespace socom::apps
