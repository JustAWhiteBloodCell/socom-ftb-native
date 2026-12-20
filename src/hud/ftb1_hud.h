#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "hud/hud.h"
#include "hud/map.h"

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
	float yaw = 0;  // of the player, from +z to +x
	std::array<float, 2> at{};  // x and z of the player
	std::optional<std::array<float, 2>> toMate;  // x and z from the player
	// A waypoint: its name, how far it is in units, and where on the screen, in pixels of the PSP's, if it is in front.
	struct Mark {
		std::string name;
		float away = 0;
		std::array<float, 2> at{};
		float shown = 1;  // how far it has faded in, 0 to 1
		bool operator==(const Mark &) const = default;
	};
	std::vector<Mark> marks;
	// An objective the map page lists, and whether it is the one now to do.
	struct Listed {
		std::string name;
		bool sub = false;
		bool current = false;
		bool operator==(const Listed &) const = default;
	};
	std::vector<Listed> objectives;
	bool operator==(const Ftb1Facts &) const = default;
};

// A node of HUD.mb by the hashes of the names of its path below HUD.mb, whose mesh is drawn; across: its width as a share of the mesh's, from the
// mesh's left edge; color: RGBA in place of the mesh's own, as the game gives some pieces; shift: from its place in the scene, after it is
// turned about its place by turn; at: in place of its place, a pixel of the screen; texture: by hash, in place of the mesh's own, or 0.
struct Ftb1Piece {
	std::vector<std::uint32_t> path;
	float across = 1;
	std::optional<std::array<std::uint8_t, 4>> color;
	std::array<float, 2> shift{};
	float turn = 0;
	std::optional<std::array<float, 2>> at;
	std::uint32_t texture = 0;
	bool operator==(const Ftb1Piece &) const = default;
};

// A line of text whose left edge is at its node, RGBA; or, with at, whose top is at that pixel and its middle across, or its left edge.
struct Ftb1Line {
	std::vector<std::uint32_t> path;
	std::string text;
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};
	std::optional<std::array<float, 2>> at;
	bool centred = false;
	bool operator==(const Ftb1Line &) const = default;
};

struct Ftb1Shown {
	std::vector<Ftb1Piece> pieces;  // in the order they are drawn
	std::vector<Ftb1Line> lines;    // after all pieces
	std::size_t underMap = 0;       // of the pieces, the first that are drawn before a map's lines
};

// The playing HUD: the teammates' boxes, the weapon's box and counts, the rifle's reticle, the compass and the waypoints.
[[nodiscard]] Ftb1Shown ftb1Playing(const Ftb1Facts &facts);
// The tactical map page: tacmap's frame, the objectives' list, the player's sign and view and the teammate's sign where they are on the map
// (ui-hud-ftb1.md, "Tactical map").
[[nodiscard]] Ftb1Shown ftb1Map(const Ftb1Facts &facts, const MapView &view);
// The map's window and where its centre is, in pixels, measured in one frame; its lines are FTB2's, at FTB2's scale.
inline constexpr MapWindow kFtb1Map{{216, 44, 467, 212}, {343.5f, 129.5f}};
// One step of the map page's buttons (ui-hud-ftb1.md, "Tactical map"): the stick moves it, R and L zoom about the window's middle,
// square goes back to the player and circle to the current objective's place, if it has one. The mouse's are ours, as FTB2's.
[[nodiscard]] MapView ftb1MoveMap(MapView view, const Buttons &buttons, const std::array<float, 2> &player, const std::optional<std::array<float, 2>> &objective);
// The magazines the weapon box counts: all of them, the loaded one among them while it has rounds, as the game's list
// (docs/re/missions-ftb1.md, Magazines). rounds: in the loaded one; spare: the rest's rounds, which the engine keeps as one pool;
// takes: what a magazine takes.
[[nodiscard]] int ftb1Magazines(int rounds, int spare, int takes);

// The two nearest marks take the HUD's two slots; one out of view or too near leaves its slot empty (ui-hud-ftb1.md, "Which marks").
// facing: the camera's yaw, taken to be the player's.
struct Ftb1Slot {
	std::size_t mark = 0;
	float shown = 1;
	bool operator==(const Ftb1Slot &) const = default;
};
[[nodiscard]] std::vector<Ftb1Slot> ftb1Slots(const std::vector<std::array<float, 3>> &marks, const std::array<float, 3> &from, float facing);
inline constexpr float kFtb1MarkAbove = 20;

}  // namespace socom::hud
