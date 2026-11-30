#pragma once

#include <SDL3/SDL.h>

#include <utility>

#include "hud/hud.h"

namespace socom::apps {

// What the keyboard and the first gamepad do to the pages of the HUD.
class HudInput {
public:
	// What is pressed counts until it is read.
	void handle(const SDL_Event &event);
	[[nodiscard]] hud::Buttons read();
	// Of the map and the pause menu: whether their button was pressed since it was last asked.
	[[nodiscard]] bool takeMap() { return std::exchange(map_, false); }
	[[nodiscard]] bool takePause() { return std::exchange(pause_, false); }
	[[nodiscard]] bool takeTeam() { return std::exchange(team_, false); }

private:
	std::uint32_t pressed_ = 0;
	bool map_ = false, pause_ = false, team_ = false;
};

}  // namespace socom::apps
