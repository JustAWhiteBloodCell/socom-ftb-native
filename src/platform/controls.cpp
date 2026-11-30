#include "platform/controls.h"

#include <algorithm>
#include <utility>

namespace socom::platform {

namespace {

// Of a stick or of two keys, as the PSP reads it.
std::uint8_t byteOf(int axis, bool low, bool high) {
	if (low != high) {
		return low ? 0 : 255;
	}
	return static_cast<std::uint8_t>(std::clamp((axis + 32768) / 256, 0, 255));
}

}  // namespace

std::optional<Controls> Controls::create() {
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
		return std::nullopt;
	}
	return Controls();
}

Controls::~Controls() {
	if (gamepad_ != nullptr) {
		SDL_CloseGamepad(gamepad_);
	}
}

void Controls::handle(const SDL_Event &event) {
	if (event.type == SDL_EVENT_GAMEPAD_ADDED && gamepad_ == nullptr) {
		gamepad_ = SDL_OpenGamepad(event.gdevice.which);
	} else if (event.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad_ != nullptr && SDL_GetGamepadID(gamepad_) == event.gdevice.which) {
		SDL_CloseGamepad(gamepad_);
		gamepad_ = nullptr;
	}
}

sim::Input Controls::read() const {
	const bool *keys = SDL_GetKeyboardState(nullptr);
	const auto axis = [this](SDL_GamepadAxis which) { return gamepad_ != nullptr ? static_cast<int>(SDL_GetGamepadAxis(gamepad_, which)) : 0; };
	const auto button = [this](SDL_GamepadButton which) { return gamepad_ != nullptr && SDL_GetGamepadButton(gamepad_, which); };
	// With the wheel they choose, and do not go anywhere.
	const bool wheel = keys[SDL_SCANCODE_V];
	const bool left = keys[SDL_SCANCODE_Q] && !wheel, right = keys[SDL_SCANCODE_E] && !wheel;
	sim::Input input;
	input.strafe = left || right || (wheel && keys[SDL_SCANCODE_Q]) || button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
	input.stickX = byteOf(axis(SDL_GAMEPAD_AXIS_LEFTX), left || keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT], right || keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]);
	input.stickY = byteOf(axis(SDL_GAMEPAD_AXIS_LEFTY), keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP], keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]);
	input.lock = keys[SDL_SCANCODE_LSHIFT] || button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
	input.stance = keys[SDL_SCANCODE_C] || button(SDL_GAMEPAD_BUTTON_NORTH);
	input.freeLook = keys[SDL_SCANCODE_F] || button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
	input.fire = keys[SDL_SCANCODE_SPACE] || button(SDL_GAMEPAD_BUTTON_SOUTH);
	input.reload = keys[SDL_SCANCODE_R] || button(SDL_GAMEPAD_BUTTON_WEST);
	input.circle = keys[SDL_SCANCODE_G] || button(SDL_GAMEPAD_BUTTON_EAST);
	input.mode = wheel || button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
	return input;
}

}  // namespace socom::platform
