#pragma once

#include <optional>
#include <string>
#include <vector>

#include "assets/library.h"
#include "character.h"
#include "convert/model.h"
#include "drawable.h"
#include "screen.h"

namespace socom::apps {

// The soldier of the team screen: the mission's player, playing a clip where the game draws them over the movies. docs/re/ui-missions.md
class TeamSoldier {
public:
	// The clip that is played there.
	static constexpr std::uint32_t kClip = 2;
	// level: a file of the mission. Nothing is drawn if the player cannot be made.
	void load(assets::Library &library, const std::string &level, render::Renderer &renderer);
	[[nodiscard]] bool of(const std::string &level) const { return loaded_ && level_ == level; }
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
	std::optional<Character> character_;
	std::vector<convert::Unposed> unposed_;
	std::optional<Drawable> drawable_;
	std::optional<double> last_;
};

}  // namespace socom::apps
