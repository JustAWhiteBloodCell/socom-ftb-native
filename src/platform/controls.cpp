#include "platform/controls.h"

#include <algorithm>
#include <span>

namespace socom::platform {

std::optional<Controls> Controls::create(Scheme scheme) {
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
		return std::nullopt;
	}
	return Controls(scheme);
}

Controls::~Controls() {
	if (gamepad_ != nullptr) {
		SDL_CloseGamepad(gamepad_);
	}
}

void Controls::handle(const SDL_Event &event) {
	switch (event.type) {
	case SDL_EVENT_GAMEPAD_ADDED:
		if (gamepad_ == nullptr) {
			gamepad_ = SDL_OpenGamepad(event.gdevice.which);
		}
		break;
	case SDL_EVENT_GAMEPAD_REMOVED:
		if (gamepad_ != nullptr && SDL_GetGamepadID(gamepad_) == event.gdevice.which) {
			SDL_CloseGamepad(gamepad_);
			gamepad_ = nullptr;
			device_ = Device::Keyboard;
		}
		break;
	case SDL_EVENT_MOUSE_MOTION:
		if (captured_ != nullptr) {
			look_.mouse(event.motion.xrel, event.motion.yrel);
		}
		break;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_DOWN: device_ = Device::Keyboard; break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN: device_ = Device::Gamepad; break;
	case SDL_EVENT_GAMEPAD_AXIS_MOTION:
		if (event.gaxis.value > 16384 || event.gaxis.value < -16384) {
			device_ = Device::Gamepad;
		}
		break;
	default: break;
	}
}

void Controls::capture(bool on) {
	SDL_Window *wanted = on && scheme_ == Scheme::Modern ? SDL_GetKeyboardFocus() : nullptr;
	if (wanted == captured_) {
		return;
	}
	if (captured_ != nullptr) {
		SDL_SetWindowRelativeMouseMode(captured_, false);
	}
	// Where the mouse cannot be held, its motion counts as far as the window goes.
	if (wanted != nullptr) {
		SDL_SetWindowRelativeMouseMode(wanted, true);
	}
	captured_ = wanted;
	look_ = {};
}

Held Controls::held() const {
	Held out;
	int count = 0;
	const bool *keys = SDL_GetKeyboardState(&count);
	std::ranges::copy(std::span(keys, std::min(static_cast<std::size_t>(count), out.keys.size())), out.keys.begin());
	// A click that gives the mouse to the window is not for the player.
	out.mouse = captured_ != nullptr ? SDL_GetMouseState(nullptr, nullptr) : 0;
	for (int i = 0; gamepad_ != nullptr && i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
		out.buttons |= static_cast<std::uint64_t>(SDL_GetGamepadButton(gamepad_, static_cast<SDL_GamepadButton>(i))) << i;
	}
	for (int i = 0; gamepad_ != nullptr && i < SDL_GAMEPAD_AXIS_COUNT; ++i) {
		out.axes[static_cast<std::size_t>(i)] = SDL_GetGamepadAxis(gamepad_, static_cast<SDL_GamepadAxis>(i));
	}
	return out;
}

}  // namespace socom::platform
