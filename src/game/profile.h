#pragma once

#include <expected>
#include <memory>
#include <string_view>

#include "game/identify.h"

// What differs between games, behind one class for each (docs/design/games.md). A profile is made when a disc is
// opened, belongs to whoever opened it, and does not change. Modules below apps never see it: each is handed
// its own part.
namespace socom::game {

class Profile {
public:
	virtual ~Profile() = default;
	[[nodiscard]] virtual Title title() const = 0;
	[[nodiscard]] virtual std::string_view name() const = 0;  // for messages
};

class Ftb2 final : public Profile {
public:
	[[nodiscard]] Title title() const override { return Title::Ftb2; }
	[[nodiscard]] std::string_view name() const override { return "Fireteam Bravo 2"; }
};

[[nodiscard]] std::unique_ptr<const Profile> profileFor(Title title);
// The profile of a disc, by its ID; an ID of no game that plays is an error.
[[nodiscard]] std::expected<std::unique_ptr<const Profile>, Error> profileFor(std::string_view discId);

}  // namespace socom::game
