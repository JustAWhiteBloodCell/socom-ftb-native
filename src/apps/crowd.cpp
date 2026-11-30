#include "crowd.h"

#include <cmath>

namespace socom::apps {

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
		if ((person.health <= 0 || person.restrained) && found != types_.end() && !lying_.contains(person.type)) {
			assets::Asset asset = found->second.asset();
			asset.textures.clear();
			lying_.emplace(person.type, Character(*library_, std::move(asset)));
		}
	}
	sim::Player prone;
	prone.stance = sim::Stance::Prone;
	for (auto &[type, character] : lying_) {
		character.step(prone, {}, seconds);
	}
	for (auto &[type, character] : types_) {
		character.step({}, {}, seconds);
	}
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
		const bool dead = person.health <= 0 || person.restrained;
		const auto lying = lying_.find(person.type);
		if (dead && lying == lying_.end()) {
			continue;
		}
		sim::Player at;
		at.position = person.position;
		at.yaw = person.yaw;
		out.push_back({person.type, (dead ? lying : found)->second.model(at)});
	}
	return out;
}

}  // namespace socom::apps
