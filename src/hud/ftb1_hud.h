#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// What Fireteam Bravo 1's HUD shows while playing: which nodes of its model HUD.mb are drawn and which lines stand at which nodes
// (docs/re/ui-hud-ftb1.md). Plain data in and out; where they are drawn is the model's.
namespace socom::hud {

struct Ftb1Facts {
	struct Who {
		float health = 1;  // 0 to 1
		int stance = 0;    // 0 standing, 1 crouching, 2 lying
		bool goes = false;  // of the teammate: on the way, following, rather than staying
	};
	Who player;
	std::optional<Who> mate;
	struct Ammo {
		int rounds = 0;     // in the magazine
		int takes = 0;      // what a magazine takes
		int magazines = 0;  // besides
	};
	std::optional<Ammo> ammo;  // of what is in the hands, if it is a gun
	bool operator==(const Ftb1Facts &) const = default;
};

// A node of HUD.mb by the hashes of the names of its path below HUD.mb, whose mesh is drawn; across: its width as a share of the mesh's, from the
// mesh's left edge; color: RGBA in place of the mesh's own, as the game gives some pieces.
struct Ftb1Piece {
	std::vector<std::uint32_t> path;
	float across = 1;
	std::optional<std::array<std::uint8_t, 4>> color;
	bool operator==(const Ftb1Piece &) const = default;
};

// A line of text whose left edge is at its node, RGBA.
struct Ftb1Line {
	std::vector<std::uint32_t> path;
	std::string text;
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};
	bool operator==(const Ftb1Line &) const = default;
};

struct Ftb1Shown {
	std::vector<Ftb1Piece> pieces;  // in the order they are drawn
	std::vector<Ftb1Line> lines;    // after all pieces
};

// The playing HUD: the teammates' boxes, the weapon's box and counts, and the rifle's reticle.
[[nodiscard]] Ftb1Shown ftb1Playing(const Ftb1Facts &facts);

}  // namespace socom::hud
