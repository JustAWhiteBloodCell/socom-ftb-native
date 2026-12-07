#pragma once

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "hud/map.h"
#include "ui/player.h"

// What is over the picture of a mission, docs/re/ui-hud.md. It only looks: nothing in the simulation depends on it.
namespace socom::hud {

// Of how hidden someone is: it is not known, and nothing is shown.
inline constexpr float kNotKnown = -1;

// Someone of the two at the right edge.
struct Who {
	std::string name;
	float health = 1;   // 0 to 1
	int posture = 0;    // the icon: the player's stance, or 1 for a teammate who does not stay where they are
	float hidden = kNotKnown;  // how well, 0 to 1
	bool operator==(const Who &) const = default;
};

// One of the mission's.
struct Objective {
	std::string title, description;
	bool secondary = false;
	bool done = false;
	std::vector<std::uint32_t> areas;  // of the map
	std::optional<std::array<float, 2>> at{};  // x and z of what it is about, if that is known
	bool operator==(const Objective &) const = default;
};

// What is on the screen.
enum class Page { Playing, Map, Pause, Team };

// What the player does to a page. The stick: to the right and down, -1 to 1.
struct Buttons {
	std::uint32_t pressed = 0;  // of ui::Pressed
	float right = 0, down = 0;
	bool zoomIn = false, zoomOut = false;
	// Not of the game: a mouse that drags the map, in pixels of the PSP's screen, and its wheel, up to zoom in.
	std::array<float, 2> dragged{};
	float wheel = 0;
};

// What is over the picture while playing: as usual, with the wheel of what is carried, or through the binoculars.
enum class View { Usual, Wheel, Scopes, Sight };  // the third is the binoculars, the last the scope of a weapon

// What is carried, by the buttons that choose it: L, R, cross, circle, square and triangle.
struct Item {
	std::string name, count;
	int mode = 0;  // of firing
	bool there = false;
	bool operator==(const Item &) const = default;
};

// Whom the reticle is on.
enum class Over { Nobody, Enemy, Other };

// What the HUD tells.
struct Facts {
	Who player, mate;
	std::string ammunition;
	int fireMode = 0;
	std::array<std::string, 2> actions;  // what can be done here, if anything
	float opened = 0;    // how much wider than at rest shots scatter, in degrees across
	Over over = Over::Nobody;
	View view = View::Usual;
	std::array<Item, 6> items;
	int inHands = 0;     // which of them
	bool launching = false;  // what is in the hands launches rockets: it has a reticle of its own
	bool aimed = true;       // what is in the hands is aimed: without, there is no reticle
	float zoom = 1;      // how many times, of the binoculars or a scope
	std::string range;   // to what is in the middle of them
	bool photo = false;  // whether one can be taken
	int strikes = 0, allStrikes = 0;  // that can be called, and could at first
	float calling = 0;   // how far the button for one has been held, of 1; below 0 until it can be again
	int drops = 0, allDrops = 0;  // supply drops, the same
	float dropping = 0;
	float yaw = 0;       // of the player, from +z to +x
	std::array<float, 2> at{};  // x and z of the player
	std::string mission;
	std::vector<Objective> objectives;  // that are told
	std::vector<std::string> choices;   // of the pause menu
	std::array<std::string, 4> sides;   // of the team menu: up, down, left, right
	bool plants = false;                // whether it is the menu for a place where a satchel can go, of which only the right can be chosen
	std::vector<std::string> orders;    // of its left list
	std::vector<std::string> carried;   // of its right one: what the teammate can throw
	std::optional<std::array<float, 2>> toMate;  // x and z from the player
	bool operator==(const Facts &) const = default;
};

// How far the reticle's ticks are from its middle.
inline constexpr float kRest = 0.55f, kWidest = 16.5f;  // standing

// Everything that its movies depend on, besides the facts. Plain data.
struct State {
	struct Movie {
		ui::PlayerState state;
		std::set<int> events;  // that it has not heard of
		bool operator==(const Movie &) const = default;
	};
	std::vector<Movie> movies;
	std::map<std::string, ui::Value, std::less<>> variables;  // of scripts, that its code sets. The simulation's are not touched.
	Facts facts;
	Page page = Page::Playing;
	MapView map;
	int selected = -1;  // of the objectives; -1: none yet
	int choice = 0;     // of the pause menu
	std::optional<int> chosen;  // until who asks for it takes it away
	std::optional<int> ordered;  // in the team menu, the same: a place in the orders, the next three for up, down and planting, then those of the right list; or -1 for nothing
	bool closed = false;   // the page has come to its end, until who asks for it takes it away
	int closing = 0;       // for how many frames it has been on its way there, or 0
	std::vector<std::uint32_t> heard;  // sounds its movies have asked for, until who plays them takes them away
	float spread = kRest;  // of the reticle
	float pictured = 0;    // how long what is in the hands is still shown over the ammunition
	bool operator==(const State &) const = default;
};

// Neither library nor texts may go before it.
class Hud {
public:
	// Says which movie is missing.
	[[nodiscard]] static std::expected<Hud, ui::Error> make(const formats::MovieLibrary &library, const formats::Texts *texts);

	// Puts a page on the screen, from its beginning.
	static void show(State &state, Page page, const Facts &facts);
	// Has the movie of a page come to its end. Buttons do nothing from then on.
	static void close(State &state);
	// One frame, and what is seen of it. The map itself is not in it.
	[[nodiscard]] std::expected<std::vector<ui::Draw>, ui::Error> step(State &state, const Facts &facts, const Buttons &buttons = {}) const;

	// A piece of the HUD that is a model: which, where and in what color.
	struct Piece {
		enum class What { View, Dial, Player, Mate, Dot, Up, Down, Left, Right, MapView, MapPlayer, MapMate, Launcher };
		What what = What::Dial;
		std::array<float, 2> shift{};  // from where the disc has it
		std::optional<std::array<float, 2>> at;  // a pixel instead, of the screen
		float turn = 0;                // about its middle, from x to y
		std::optional<std::array<std::uint8_t, 4>> color;  // in place of its own
		float scale = 1;
	};
	[[nodiscard]] static std::vector<Piece> pieces(const State &state);
	// Where the picture of one of the things carried is, from the eye, and how large. docs/re/ui-hud.md
	struct Picture {
		std::size_t item = 0;
		std::array<float, 3> at{};
		float scale = 1;
	};
	[[nodiscard]] static std::vector<Picture> pictures(const State &state);

private:
	Hud() = default;
	const std::vector<ui::Player> &players(Page page, View view) const;

	std::array<std::vector<ui::Player>, 7> players_;  // of pages, and of the other views of playing
};

// Where on the compass's dial a sign goes, from its middle: to is x and z from the player, yaw theirs. At 23/300 of the distance, at least 2.3
// and at most 23, docs/re/ui-hud.md.
[[nodiscard]] std::array<float, 2> dialPlace(const std::array<float, 2> &to, float yaw);

}  // namespace socom::hud
