#pragma once

#include <SDL3/SDL.h>

#include <optional>
#include <utility>

#include "platform/bindings.h"

namespace socom::platform {

// What the keyboard, the mouse and the first gamepad say, as the simulation wants it. All work at once.
class Controls {
public:
	[[nodiscard]] static std::optional<Controls> create(Scheme scheme);
	Controls(Controls &&other) noexcept : gamepad_(std::exchange(other.gamepad_, nullptr)), scheme_(other.scheme_), device_(other.device_), look_(other.look_), captured_(std::exchange(other.captured_, nullptr)) {}
	Controls &operator=(Controls &&) = delete;
	~Controls();

	// To be told when a gamepad comes or goes, and of the mouse.
	void handle(const SDL_Event &event);
	// Whether the mouse is the player's, or moves over the desktop. It has no part in the legacy scheme.
	void capture(bool on);
	[[nodiscard]] Held held() const;
	[[nodiscard]] sim::Input read() { return inputOf(scheme_, held(), look_); }
	// What was used last.
	[[nodiscard]] Device device() const { return device_; }

private:
	explicit Controls(Scheme scheme) : scheme_(scheme) {}
	SDL_Gamepad *gamepad_ = nullptr;
	Scheme scheme_;
	Device device_ = Device::Keyboard;
	Look look_;
	SDL_Window *captured_ = nullptr;  // whose mouse is the player's
};

}  // namespace socom::platform
