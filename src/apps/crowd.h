#pragma once

#include <map>
#include <set>

#include "character.h"
#include "sim/combat.h"

namespace socom::apps {

// What the simulation has to know of how people fall down dead, from the disc.
[[nodiscard]] std::vector<sim::Arsenal::Fall> falls(assets::Library &library);

// Shows the other people of a mission, standing. Nothing in the simulation depends on it.
class Crowd {
public:
	Crowd(assets::Library &library, std::string level);

	// Makes sure that these can be shown. Says what could not be loaded, once for each type.
	[[nodiscard]] std::vector<std::string> gather(std::span<const sim::Person> people);

	// Goes on by a step of the simulation.
	void step(std::span<const sim::Person> people, float seconds);

	struct Shown {
		std::uint32_t type = 0;
		Character::Posed posed;
	};
	// Whether someone can be in a picture, from a point and looking that way.
	[[nodiscard]] static bool inSight(const sim::Person &person, const sim::Vector &eye, float yaw, float range);
	// Those who can, as they stand.
	[[nodiscard]] std::vector<Shown> near(std::span<const sim::Person> people, const sim::Vector &eye, float yaw, float range) const;

	// Of someone's weapon.
	[[nodiscard]] std::optional<Character::Muzzle> muzzle(const sim::Person &person) const;

	const std::map<std::uint32_t, Character> &types() const { return types_; }

private:
	assets::Library *library_;
	std::string level_;
	std::map<std::uint32_t, Character> types_;  // one poses for all of its type
	std::map<std::uint32_t, Character> lying_;  // of types of which someone is dead
	std::map<std::uint32_t, Character> restrained_, surrendered_;
	std::map<std::uint32_t, Character> running_, walking_, crouching_;
	std::set<std::uint32_t> tried_;
	bool fall_ = false;  // whether the disc has how people fall
};

}  // namespace socom::apps
