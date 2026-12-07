#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <vector>

#include "character.h"
#include "sim/combat.h"
#include "sim/rules.h"

namespace socom::apps {

// What the simulation has to know of how people fall down dead, from the disc.
[[nodiscard]] std::vector<sim::Arsenal::Fall> falls(assets::Library &library);

// How someone is shown, and how they go from one such way to another.
enum class Pose { Standing, Lying, Restrained, Surrendered, Crouching, Running, Walking, FightAhead, FightBack, FightRight, FightLeft, Dying, Flinching, Acting };
// The clip that another goes on from, as they come one after the other, or None.
[[nodiscard]] sim::Clip clipBefore(sim::Clip clip);
// How someone is shown. Where the game's rules say so (sim::Rules::asleepCrouch), who has not been awake yet crouches, as everyone
// asleep at a mission's start does in Fireteam Bravo 2 (docs/re/animsets.md, *Kinds of character*); once awake (sim::Person::woke)
// they stand, and keep standing if they sleep again.
[[nodiscard]] Pose poseShown(const sim::Person &person, bool fall, bool asleepCrouch);
// Of one who goes, by where that is from where they look.
[[nodiscard]] Pose poseOfGoing(const sim::Person &person);
struct PoseChange {
	Pose from = Pose::Standing, to = Pose::Standing;
	float since = kDone;
	static constexpr float kDone = 1000;  // more than any change takes
	void step(Pose now, float seconds);
	// How much is of what they go to.
	[[nodiscard]] float share() const;
	// Whether they go between standing and crouching.
	[[nodiscard]] bool stance() const;
	// Between standing and crouching they play their kind's clip of getting down, which takes so long: forwards going down,
	// backwards getting up (docs/re/animsets.md). How far into it they are, or nothing if they do not change so or it is over.
	[[nodiscard]] std::optional<float> intoStance(float takes) const;
};

// Shows the other people of a mission, standing. Nothing in the simulation depends on it.
class Crowd {
public:
	Crowd(assets::Library &library, std::string level, const sim::Rules &rules);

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
	sim::ClipNumbers numbers_;  // of this disc
	std::string level_;
	std::map<std::uint32_t, Character> types_;  // one poses for all of its type
	std::map<Pose, std::map<std::uint32_t, Character>> others_;  // in other ways, of types of which someone is shown so
	std::set<std::uint32_t> tried_;
	[[nodiscard]] const Character *shownAs(std::uint32_t type, Pose pose) const;
	std::vector<PoseChange> changes_;  // of each of the people
	bool fall_ = false;  // whether the disc has how people fall
	bool asleepCrouch_;  // of the game's rules
	std::vector<sim::rules::StillOf> stills_;  // so
};

}  // namespace socom::apps
