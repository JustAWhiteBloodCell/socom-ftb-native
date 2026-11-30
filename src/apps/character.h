#pragma once

#include "assets/library.h"
#include "convert/motion.h"
#include "sim/simulation.h"

namespace socom::apps {

// Shows a player of the simulation as an animated character. Nothing in the simulation depends on it.
class Character {
public:
	// Which clip or blend a player plays, by the numbers of FTB2's animations (docs/re/animations.md), and for a blend how long
	// the change to it takes.
	struct Choice {
		std::uint32_t number = 0;
		bool backwards = false;
		float fade = 0;
		bool operator==(const Choice &) const = default;
	};
	[[nodiscard]] static Choice choose(const sim::Player &player, const std::array<float, 2> &aim);

	// An asset posed by the bones of each of its pieces, turned and moved to where the player is.
	[[nodiscard]] static convert::Model standing(const assets::Asset &asset, std::vector<std::vector<convert::Matrix>> bones, const sim::Player &player,
													 std::vector<convert::Matrix> carried = {});

	// only: a clip that they play whatever the player does, by its number.
	Character(assets::Library &library, assets::Asset asset, std::optional<std::uint32_t> only = std::nullopt) : library_(&library), asset_(std::move(asset)), motions_(asset_.pieces.size()), only_(only) {}

	// Goes on by a step of the simulation.
	void step(const sim::Player &player, const std::array<float, 2> &aim, float seconds);
	// The model where the player is.
	[[nodiscard]] convert::Model model(const sim::Player &player) const;
	const assets::Asset &asset() const { return asset_; }

private:
	assets::Library *library_;
	assets::Asset asset_;
	std::vector<convert::Motion> motions_;  // of each piece
	std::optional<std::uint32_t> only_;
	std::optional<Choice> playing_;
};

}  // namespace socom::apps
