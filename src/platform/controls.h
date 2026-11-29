#pragma once

#include <SDL3/SDL.h>

#include <optional>

#include "sim/simulation.h"

namespace socom::platform {

// What the keyboard and the first gamepad say, as the simulation wants it. Both work at once.
class Controls {
public:
	[[nodiscard]] static std::optional<Controls> create();
	Controls(Controls &&other) noexcept : gamepad_(std::exchange(other.gamepad_, nullptr)) {}
	Controls &operator=(Controls &&) = delete;
	~Controls();

	// To be told when a gamepad comes or goes.
	void handle(const SDL_Event &event);
	[[nodiscard]] sim::Input read() const;

private:
	Controls() = default;
	SDL_Gamepad *gamepad_ = nullptr;
};

}  // namespace socom::platform
