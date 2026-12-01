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

void HudInput::mouse(const SDL_Event &event, hud::Page page, float scale) {
	if (page == hud::Page::Playing) {
		return;
	}
	const bool map = page == hud::Page::Map;
	if (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.y != 0) {
		if (map) {
			wheel_ += event.wheel.y;
		} else {
			pressed_ |= event.wheel.y > 0 ? ui::kUp : ui::kDown;
		}
	} else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT && !map) {
		pressed_ |= ui::kCross;
	} else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT) {
		(map ? map_ : page == hud::Page::Team ? team_ : pause_) = true;
	} else if (event.type == SDL_EVENT_MOUSE_MOTION && map && (event.motion.state & SDL_BUTTON_LMASK) != 0) {
		dragged_[0] += event.motion.xrel * scale;
		dragged_[1] += event.motion.yrel * scale;
	} else if (event.type == SDL_EVENT_MOUSE_MOTION && page == hud::Page::Team) {
		// So far in a direction chooses the side that is there.
		constexpr float kFlick = 25;
		flick_[0] += event.motion.xrel * scale;
		flick_[1] += event.motion.yrel * scale;
		const bool across = std::abs(flick_[0]) >= std::abs(flick_[1]);
		const float far = flick_[across ? 0 : 1];
		if (std::abs(far) >= kFlick) {
			pressed_ |= across ? (far < 0 ? ui::kLeft : ui::kRight) : (far < 0 ? ui::kUp : ui::kDown);
			flick_ = {};
		}
	}
	if (page != hud::Page::Team) {
		flick_ = {};
	}
}

hud::Buttons HudInput::read(const platform::Layout &layout, const platform::Held &held) {
	// Not by what is for something else on pages: the arrows of the legacy scheme are.
	const auto on = [&](Action action) {
		return std::ranges::any_of(layout.rows(), [&](const platform::Binding &row) {
			return row.action == action && platform::isHeld(held, row.source) &&
				   (action >= Action::Up || std::ranges::none_of(layout.rows(), [&](const platform::Binding &other) { return other.action >= Action::Up && other.source == row.source; }));
		});
	};
	const auto axis = [&](SDL_GamepadAxis which) { return beyond(static_cast<float>(held.axes[which]) / 32767); };
	const auto both = [](float stick, bool less, bool more) { return less != more ? (less ? -1.f : 1.f) : stick; };
	hud::Buttons out;
	out.pressed = std::exchange(pressed_, 0);
	out.right = both(axis(SDL_GAMEPAD_AXIS_LEFTX), on(Action::Left), on(Action::Right));
	out.down = both(axis(SDL_GAMEPAD_AXIS_LEFTY), on(Action::Forward), on(Action::Back));
	out.dragged = std::exchange(dragged_, {});
	out.wheel = std::exchange(wheel_, 0.f);
	out.zoomOut = on(Action::ZoomOut);
	out.zoomIn = on(Action::ZoomIn);
	return out;
}

}  // namespace socom::apps
