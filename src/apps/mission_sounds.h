#pragma once

#include <map>
#include <span>
#include <optional>
#include <vector>

#include "assets/library.h"
#include "sim/ground.h"
#include "sim/simulation.h"

namespace socom::apps {

// Which sounds go with what happens in a mission. Only names them, so that it can be tested: who plays them is Sounds. docs/re/sound-list.md
class MissionSounds {
public:
	// program: the mission's scripts, which what shots do is in.
	MissionSounds(assets::Library::Sounds about, assets::Library::Effects effects, const formats::Program &program);

	struct Sound {
		std::uint32_t name = 0;
		std::optional<sim::Vector> at;  // nothing: where the player is
		float part = 1;
		bool operator==(const Sound &) const = default;
	};
	// away: from who hears it. Nothing is heard of the first if it is farther than the weapon is heard.
	[[nodiscard]] std::optional<std::uint32_t> shot(std::uint32_t weapon, bool own, bool quiet, float away) const;
	[[nodiscard]] std::vector<std::uint32_t> strike(std::uint32_t weapon, std::uint32_t material) const;
	[[nodiscard]] std::vector<std::uint32_t> blast(std::uint32_t weapon) const;

	// Where a shot ends in someone.
	[[nodiscard]] static std::uint32_t intoBody();

	// Since the step before: steps, landing, reloading, the player's pain and death, throwing, what is thrown, and planting. weapon: in the player's hands.
	[[nodiscard]] std::vector<Sound> moved(const sim::Ground &ground, const sim::State &state, std::uint32_t weapon, std::span<const std::uint32_t> thrown = {});
	// The ambient loop: of the palette's record that the polygon under the player's feet names; one of 0 keeps the one there was.
	// What ends and what begins, if it changes. docs/re/sound-list.md
	struct Change {
		std::uint32_t ends = 0, begins = 0;
		bool operator==(const Change &) const = default;
	};
	[[nodiscard]] Change ambience(const sim::Ground &ground, const sim::State &state);
	// Forgets the step before, as of a state that is loaded.
	void clear();

private:
	struct Walker {
		sim::Vector at{};
		float gone = 0;
		bool known = false;
	};
	// What is thrown and was there before.
	struct Flying {
		sim::Vector at{};
		float up = 0;
	};
	[[nodiscard]] std::uint32_t death(std::uint32_t type) const;
	// What something thrown sounds like on a material.
	[[nodiscard]] std::uint32_t bounce(std::uint32_t weapon, std::uint32_t material) const;
	[[nodiscard]] std::vector<std::uint32_t> ofScript(std::uint32_t weapon, std::uint32_t sort, std::uint32_t material) const;
	[[nodiscard]] const formats::StepSounds *under(const sim::Ground &ground, const sim::Vector &feet) const;
	// The sound of a step, if one is done.
	std::uint32_t walk(Walker &walker, const sim::Ground &ground, const sim::Vector &feet, sim::Stance stance) const;

	assets::Library::Sounds about_;
	std::uint32_t ambience_ = 0;  // the loop that plays
	assets::Library::Effects effects_;
	std::map<std::uint32_t, std::vector<std::uint32_t>> scripts_;  // the sounds of those that effects name
	Walker player_;
	std::vector<Walker> people_;
	bool grounded_ = true;
	float reload_ = 0;
	float health_ = 0;
	bool aiming_ = false;
	sim::Act act_ = sim::Act::None;
	std::vector<Flying> flying_;
	bool known_ = false;
};

}  // namespace socom::apps
