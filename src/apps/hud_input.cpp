#include "hud_input.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace socom::apps {

namespace {

// As much of the stick as the game's dead zone leaves.
float beyond(float value) {
	constexpr float kDead = 0.2f;
	return std::abs(value) <= kDead ? 0 : std::copysign(std::min((std::abs(value) - kDead) / (1 - kDead), 1.f), value);
}

SDL_Gamepad *firstGamepad() {
	int count = 0;
	SDL_JoystickID *ids = SDL_GetGamepads(&count);
	SDL_Gamepad *pad = ids != nullptr && count > 0 ? SDL_GetGamepadFromID(ids[0]) : nullptr;
	SDL_free(ids);
	return pad;
}

}  // namespace

void HudInput::handle(const SDL_Event &event) {
	if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
		switch (event.key.key) {
		case SDLK_TAB: map_ = true; break;
		case SDLK_P: pause_ = true; break;
		case SDLK_G: team_ = true; break;
		case SDLK_LEFT: pressed_ |= ui::kLeft; break;
		case SDLK_RIGHT: pressed_ |= ui::kRight; break;
		case SDLK_UP: pressed_ |= ui::kUp; break;
		case SDLK_DOWN: pressed_ |= ui::kDown; break;
		case SDLK_RETURN:
		case SDLK_X: pressed_ |= ui::kCross; break;
		case SDLK_Z:
		case SDLK_BACKSPACE: pressed_ |= ui::kCircle; break;
		case SDLK_SPACE: pressed_ |= ui::kSquare; break;
		default: break;
		}
	} else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
		switch (event.gbutton.button) {
		case SDL_GAMEPAD_BUTTON_BACK: map_ = true; break;
		case SDL_GAMEPAD_BUTTON_START: pause_ = true; break;
		case SDL_GAMEPAD_BUTTON_DPAD_UP: pressed_ |= ui::kUp; break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN: pressed_ |= ui::kDown; break;
		case SDL_GAMEPAD_BUTTON_SOUTH: pressed_ |= ui::kCross; break;
		case SDL_GAMEPAD_BUTTON_EAST:
			pressed_ |= ui::kCircle;
			team_ = true;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT: pressed_ |= ui::kLeft; break;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: pressed_ |= ui::kRight; break;
		case SDL_GAMEPAD_BUTTON_WEST: pressed_ |= ui::kSquare; break;
		default: break;
		}
	}
}

hud::Buttons HudInput::read() {
	const bool *keys = SDL_GetKeyboardState(nullptr);
	SDL_Gamepad *pad = firstGamepad();
	const auto axis = [&](SDL_GamepadAxis which) { return pad != nullptr ? beyond(static_cast<float>(SDL_GetGamepadAxis(pad, which)) / 32767) : 0.f; };
	const auto button = [&](SDL_GamepadButton which) { return pad != nullptr && SDL_GetGamepadButton(pad, which); };
	const auto both = [](float stick, bool less, bool more) { return less != more ? (less ? -1.f : 1.f) : stick; };
	hud::Buttons out;
	out.pressed = std::exchange(pressed_, 0);
	out.right = both(axis(SDL_GAMEPAD_AXIS_LEFTX), keys[SDL_SCANCODE_A], keys[SDL_SCANCODE_D]);
	out.down = both(axis(SDL_GAMEPAD_AXIS_LEFTY), keys[SDL_SCANCODE_W], keys[SDL_SCANCODE_S]);
	out.zoomOut = keys[SDL_SCANCODE_Q] || button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
	out.zoomIn = keys[SDL_SCANCODE_E] || button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
	return out;
}

}  // namespace socom::apps
