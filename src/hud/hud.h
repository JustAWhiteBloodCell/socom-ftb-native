#pragma once

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ui/player.h"

// What is over the picture of a mission, docs/re/ui-hud.md. It only looks: nothing in the simulation depends on it.
namespace socom::hud {

// Of how hidden someone is: it is not known, and nothing is shown.
inline constexpr float kNotKnown = -1;

// Someone of the two at the right edge.
struct Who {
	std::string name;
	float health = 1;   // 0 to 1
	int posture = 0;    // the icon
	float hidden = kNotKnown;  // how well, 0 to 1
	bool operator==(const Who &) const = default;
};

// What the HUD tells.
struct Facts {
	Who player, mate;
	std::string ammunition;
	int fireMode = 0;
	std::array<std::string, 2> actions;  // what can be done here, if anything
	float push = 0;      // of the player's stick, 0 to 1
	float yaw = 0;       // of the player, from +z to +x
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
	float spread = kRest;  // of the reticle
	int still = 0;         // frames since it was pushed apart
	bool operator==(const State &) const = default;
};

// Neither library nor texts may go before it.
class Hud {
public:
	// The movies that are there while playing. Says which is missing.
	[[nodiscard]] static std::expected<Hud, ui::Error> make(const formats::MovieLibrary &library, const formats::Texts *texts);

	// One frame, and what is seen of it.
	[[nodiscard]] std::expected<std::vector<ui::Draw>, ui::Error> step(State &state, const Facts &facts) const;

	// A piece of the HUD that is a model: which, where and in what color.
	struct Piece {
		enum class What { View, Dial, Player, Mate, Dot, Up, Down, Left, Right };
		What what = What::Dial;
		std::array<float, 2> shift{};  // from where the disc has it
		float turn = 0;                // about its middle, from x to y
		std::optional<std::array<std::uint8_t, 4>> color;  // in place of its own
	};
	[[nodiscard]] static std::vector<Piece> pieces(const State &state);

private:
	Hud() = default;
	std::vector<ui::Player> players_;
};

}  // namespace socom::hud
