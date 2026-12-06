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
};

// The discs that play. Another region's disc joins only once the checkers of tools/re/ hold on it. Fireteam Bravo 1 has a
// profile but no release here until it plays.
inline constexpr std::array<Release, 1> kReleases{{
	{"UCUS-98645", Title::Ftb2, "Fireteam Bravo 2"},
}};

// The game of a disc ID. Another ID is an error that says which discs play.
[[nodiscard]] std::expected<Title, Error> identify(std::string_view discId);

// "Fireteam Bravo 2 (UCUS-98645)", and so on, for messages.
[[nodiscard]] std::string playable();

}  // namespace socom::game
