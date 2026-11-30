#include "hud_input.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace socom::apps {

using platform::Action;

namespace {

// As much of the stick as the game's dead zone leaves.
float beyond(float value) {
	constexpr float kDead = 0.2f;
	return std::abs(value) <= kDead ? 0 : std::copysign(std::min((std::abs(value) - kDead) / (1 - kDead), 1.f), value);
}

}  // namespace

void HudInput::press(Action action) {
	switch (action) {
	case Action::Map: map_ = true; break;
	case Action::Pause: pause_ = true; break;
	case Action::Circle: team_ = true; break;
	case Action::Up: pressed_ |= ui::kUp; break;
	case Action::Down: pressed_ |= ui::kDown; break;
	case Action::PageLeft: pressed_ |= ui::kLeft; break;
	case Action::PageRight: pressed_ |= ui::kRight; break;
	case Action::Choose: pressed_ |= ui::kCross; break;
	case Action::Leave: pressed_ |= ui::kCircle; break;
	case Action::Center: pressed_ |= ui::kSquare; break;
	default: break;
	}
}

hud::Buttons HudInput::read(const platform::Held &held) {
	// The same with both schemes, and the arrows of the legacy one are for other things here.
	const auto on = [&](Action action) { return platform::isHeld(platform::Scheme::Modern, held, action); };
	const auto axis = [&](SDL_GamepadAxis which) { return beyond(static_cast<float>(held.axes[which]) / 32767); };
	const auto both = [](float stick, bool less, bool more) { return less != more ? (less ? -1.f : 1.f) : stick; };
	hud::Buttons out;
	out.pressed = std::exchange(pressed_, 0);
	out.right = both(axis(SDL_GAMEPAD_AXIS_LEFTX), on(Action::Left), on(Action::Right));
	out.down = both(axis(SDL_GAMEPAD_AXIS_LEFTY), on(Action::Forward), on(Action::Back));
	out.zoomOut = on(Action::ZoomOut);
	out.zoomIn = on(Action::ZoomIn);
	return out;
}

}  // namespace socom::apps
