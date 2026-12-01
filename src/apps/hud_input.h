#pragma once

#include <utility>

#include "hud/hud.h"
#include "platform/bindings.h"

namespace socom::apps {

// What the keyboard, the mouse and the first gamepad do to the pages of the HUD.
class HudInput {
public:
	// What is pressed counts until it is read.
	void press(platform::Action action);
	// The mouse on a page: the wheel and buttons choose, and it drags the map. scale: pixels of the PSP's screen for one of its.
	void mouse(const SDL_Event &event, hud::Page page, float scale);
	[[nodiscard]] hud::Buttons read(const platform::Layout &layout, const platform::Held &held);
	// Of the map and the pause menu: whether their button was pressed since it was last asked.
	[[nodiscard]] bool takeMap() { return std::exchange(map_, false); }
	[[nodiscard]] bool takePause() { return std::exchange(pause_, false); }
	[[nodiscard]] bool takeTeam() { return std::exchange(team_, false); }

private:
	std::uint32_t pressed_ = 0;
	std::array<float, 2> dragged_{}, flick_{};
	float wheel_ = 0;
	bool map_ = false, pause_ = false, team_ = false;
};

}  // namespace socom::apps
