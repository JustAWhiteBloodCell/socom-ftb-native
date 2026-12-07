#pragma once

#include "assets/library.h"
#include "convert/motion.h"
#include "sim/clips.h"
#include "sim/simulation.h"

namespace socom::apps {

// How something is turned that looks along -z in its own space, as a character does, to face yaw.
[[nodiscard]] convert::Matrix turned(float yaw);
// How a grenade is turned that flies: over, the way it goes. How fast is ours.
[[nodiscard]] convert::Matrix tumbled(const sim::Thrown &one);
// How a round that a launcher fires is turned: its x along the way it goes (ours, by pictures).
[[nodiscard]] convert::Matrix pointed(const sim::Thrown &one);

// Shows a player of the simulation as an animated character. Nothing in the simulation depends on it.
class Character {
public:
	// Which clip or blend a player plays, by the disc's numbers of them (n, docs/re/animations.md), and for a blend how long
	// the change to it takes. A clip the disc lacks is 0: nothing new is played.
	struct Choice {
		std::uint32_t number = 0;
		bool backwards = false;
		float fade = 0;
		bool operator==(const Choice &) const = default;
	};
	[[nodiscard]] static Choice choose(const sim::Player &player, const std::array<float, 2> &aim, const sim::ClipNumbers &n);
	// The clip of the upper body that is played over that, or 0: of who reloads, throws or changes weapons while they go.
	// Before the player has done anything a mission's first clip of standing still is played: begun says whether they have.
	[[nodiscard]] static Choice first(Choice choice, bool &begun, const sim::ClipNumbers &n);
	[[nodiscard]] static std::uint32_t chooseOver(const sim::Player &player, const std::array<float, 2> &aim, const sim::ClipNumbers &n);

	// What the card poses an asset with: the matrices for its unposed vertices, and where all of it is moved to after them.
	struct Posed {
		std::vector<convert::Matrix> palette;
		sim::Vector at{};
		float reach = 40;  // more than any of it is from there: than a body in any pose, with what is held
	};
	// By the bones of each of its pieces, turned and moved to where the player is.
	[[nodiscard]] static Posed standing(const assets::Asset &asset, std::vector<std::vector<convert::Matrix>> bones, const sim::Player &player,
													 std::vector<convert::Matrix> carried = {});

	// only: a clip that they play whatever the player does, by its number. still: the action they play standing still, as
	// ofKind takes it.
	Character(assets::Library &library, assets::Asset asset, std::optional<std::uint32_t> only = std::nullopt,
			  std::optional<std::uint32_t> still = std::nullopt);

	// Goes on by a step of the simulation.
	void step(const sim::Player &player, const std::array<float, 2> &aim, float seconds);
	// Where the player is.
	[[nodiscard]] Posed posed(const sim::Player &player) const;
	// So far, from 0 to 1, from how another of the same asset stands.
	[[nodiscard]] Posed posed(const sim::Player &player, const Character &from, float share) const;
	// With a clip by its number, so long after it began, from how they stand now or the end of the clip before, and back to how they stand if it is over in so long.
	[[nodiscard]] Posed after(const sim::Player &player, std::uint32_t number, float seconds, std::optional<float> left = std::nullopt, std::uint32_t before = 0) const;
	const assets::Asset &asset() const { return asset_; }
	// The disc's numbers of the clips, as this kind of character plays them.
	const sim::ClipNumbers &numbers() const { return numbers_; }

	// The end of the barrel of what is held, and which way it points. Nothing without a weapon.
	struct Muzzle {
		sim::Vector at{}, way{};
	};
	[[nodiscard]] std::optional<Muzzle> muzzle(const sim::Player &player) const;
	// How high the first bone, the hips, is in the pose shown. None before anything is played.
	[[nodiscard]] std::optional<float> hips() const;

private:
	assets::Library *library_;
	sim::ClipNumbers numbers_;  // of this disc
	assets::Asset asset_;
	std::vector<convert::Motion> motions_;  // of each piece
	std::optional<std::uint32_t> only_;
	// What is played over it.
	struct Over {
		std::uint32_t number = 0;
		std::size_t clip = 0;
		float since = 0, share = 0;
		bool ends = false;
	};
	[[nodiscard]] convert::LocalPose shown(std::size_t piece) const;
	Over over_;
	std::optional<Choice> playing_;
	bool begun_ = false;  // whether the player did anything yet: before, standing still is another clip
	std::optional<std::pair<std::size_t, sim::Vector>> barrel_;  // of which piece, and where on it
};

// A library of people has each of them whole in a mesh moved by bones, on both discs, so that all its meshes at once are
// people standing in each other. Which piece is the first of them, if there are two or more; nothing if not.
[[nodiscard]] std::optional<std::size_t> firstOfPeople(const assets::Asset &asset);

}  // namespace socom::apps
