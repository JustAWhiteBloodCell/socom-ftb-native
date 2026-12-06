#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "disc/disc.h"

// Which game a disc is, by its ID alone. Kept apart from the profiles, which bring the readers and rules, so
// that the launcher can ask without them (docs/design/games.md).
namespace socom::game {

using disc::Error;
using disc::ErrorCode;

enum class Title : std::uint8_t { Ftb2, Ftb1 };

struct Release {
	std::string_view id;  // as vfs::discId gives it
	Title title;
	std::string_view name;
	bool plays = false;  // else it can only be looked at, with tools and the viewer
};

// The discs that are known. Another region's disc joins only once the checkers of tools/re/ hold on it.
inline constexpr std::array<Release, 2> kReleases{{
	{"UCUS-98645", Title::Ftb2, "Fireteam Bravo 2", true},
	{"UCUS-98615", Title::Ftb1, "Fireteam Bravo", false},
}};

// The game of a disc ID that plays. Another ID is an error that says which discs play.
[[nodiscard]] std::expected<Title, Error> identify(std::string_view discId);
// The game of a disc ID that is known, whether it plays or not, for what only looks at a disc.
[[nodiscard]] std::expected<Title, Error> known(std::string_view discId);

// "Fireteam Bravo 2 (UCUS-98645)", and so on, for messages.
[[nodiscard]] std::string playable();

}  // namespace socom::game
