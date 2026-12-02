#pragma once

#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "assets/library.h"
#include "character.h"
#include "convert/model.h"
#include "drawable.h"
#include "screen.h"

namespace socom::apps {

// The soldier of the team screen: the mission's player or the teammate, playing a clip where the game draws them over the movies. docs/re/ui-missions.md
class TeamSoldier {
public:
	// The clip that is played there.
	static constexpr std::uint32_t kClip = 2;
	// Who of the mission's characters, as valve_UiCharSet says: 1 the player, 2 to 4 those after them.
	static constexpr std::uint32_t kPlayer = 1, kLast = 4;
	// Which of the mission's characters that is, of so many; none if no such one.
	[[nodiscard]] static std::optional<std::size_t> place(std::uint32_t who, std::size_t characters);
	// level: a file of the mission. Nothing is drawn if that one cannot be made.
	// items: what they have, as a loadout has it; none for what the mission gives them.
	void load(assets::Library &library, const std::string &level, std::uint32_t who, std::span<const std::uint32_t> items, render::Renderer &renderer);
	[[nodiscard]] bool of(const std::string &level, std::uint32_t who, std::span<const std::uint32_t> items) const {
		return loaded_ && level_ == level && who_ == who && std::ranges::equal(items_, items);
	}
	// At so many seconds now: the clip goes on by what has passed since the last time.
	[[nodiscard]] Screen::Models draw(double now);
	// Before the renderer goes.
	void forget() { *this = {}; }

	// Where a posed vertex comes on the screen, in clip coordinates with y down, as the HUD's projection has it from the eye; none behind it.
	[[nodiscard]] static std::optional<std::array<float, 2>> onScreen(const std::array<float, 3> &at);
	// A vertex moved by a palette: by its weights, or as it is without any.
	[[nodiscard]] static std::array<float, 3> skinned(const convert::Unposed &vertex, const std::vector<convert::Matrix> &palette);

private:
	bool loaded_ = false;
	std::string level_;
	std::uint32_t who_ = 0;
	std::vector<std::uint32_t> items_;
	std::optional<Character> character_;
	std::vector<convert::Unposed> unposed_;
	std::optional<Drawable> drawable_;
	std::optional<double> last_;
};

}  // namespace socom::apps
