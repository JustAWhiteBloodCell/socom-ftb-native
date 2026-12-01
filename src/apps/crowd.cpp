#include "crowd.h"

#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

// The clips of someone who was restrained and lies, and of someone who surrendered, by their names.
constexpr std::uint32_t kRestrained = 326, kSurrendered = 202;
constexpr float kRuns = 30;  // faster than that they are shown running

enum class Pose { Standing, Lying, Restrained, Surrendered, Crouching, Running, Walking };

Pose poseOf(const sim::Person &person) {
	if (person.health <= 0) {
		return Pose::Lying;
	}
	if (person.restrained || person.surrendered) {
		return person.restrained ? Pose::Restrained : Pose::Surrendered;
	}
	if (person.mind.going) {
		return person.mind.speed > kRuns ? Pose::Running : Pose::Walking;
	}
	return person.stance == sim::Stance::Prone ? Pose::Lying : person.stance == sim::Stance::Crouching ? Pose::Crouching : Pose::Standing;
}

}  // namespace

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
		const Pose pose = poseOf(person);
		if (pose == Pose::Standing || found == types_.end()) {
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
	return found->second.muzzle(at);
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
		const Pose pose = poseOf(person);
		const bool other = pose != Pose::Standing;
		const auto &all = pose == Pose::Lying ? lying_ : pose == Pose::Restrained ? restrained_ : pose == Pose::Surrendered ? surrendered_ : pose == Pose::Crouching ? crouching_ : pose == Pose::Running ? running_ : walking_;
		const auto lying = all.find(person.type);
		if (other && lying == all.end()) {
			continue;
		}
		sim::Player at;
		at.position = person.position;
		at.yaw = person.yaw;
		out.push_back({person.type, (other ? lying : found)->second.posed(at)});
	}
	return out;
}

}  // namespace socom::apps
