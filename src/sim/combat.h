#pragma once

#include <map>

#include "formats/characters.h"
#include "formats/weapon.h"
#include "sim/simulation.h"

namespace socom::sim {

// What a mission's files say about who can be hurt and by what. Does not change, so it is not part of a state. docs/re/weapons.md
struct Arsenal {
	// Points of the six parts of a body, and of the armour on each.
	struct Body {
		std::array<float, kParts> whole{}, armour{};
		bool hostile = false;  // to the player: what target lock is for
		bool operator==(const Body &) const = default;
	};
	std::optional<formats::Firearm> weapon;  // the player's
	float damage = 0;                        // of a shot of it, in points, near by
	std::map<std::uint32_t, Body> bodies;    // by type of character
};

// Of a mission's characters, whose first is the player and whose first four are the two teams, and all weapons.
[[nodiscard]] Arsenal arsenal(const formats::Characters &characters, const formats::Firearms &firearms);

// Gives the player of a state that begins full magazines, and everyone there their parts and armour.
void arm(const Arsenal &arsenal, State &state);

// Goes on by one step: the player's weapon, and what it hits. After the step that moves the player.
void step(const Ground &ground, const Arsenal &arsenal, State &state, const Input &input);

// Takes points off one part of someone.
void hurt(const Arsenal::Body &body, Person &person, std::size_t part, float points);

// What a shot of a weapon does at a distance, in points.
[[nodiscard]] float pointsAt(const Arsenal &arsenal, float distance);

}  // namespace socom::sim
