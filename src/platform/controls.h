#pragma once

#include <SDL3/SDL.h>

#include <optional>
#include <utility>

#include "platform/bindings.h"

namespace socom::platform {

// What the keyboard, the mouse and the first gamepad say, as the simulation wants it. All work at once.
class Controls {
public:
	[[nodiscard]] static std::optional<Controls> create(Layout layout);
	Controls(Controls &&other) noexcept
		: gamepad_(std::exchange(other.gamepad_, nullptr)), layout_(std::move(other.layout_)), device_(other.device_), look_(other.look_), captured_(std::exchange(other.captured_, nullptr)), now_(other.now_), tapped_(other.tapped_), past_(other.past_), binoculars_(other.binoculars_), aims_(other.aims_) {}
	Controls &operator=(Controls &&) = delete;
	~Controls();

	// To be told of all events. What begins with it.
	std::vector<Action> handle(const SDL_Event &event);
	// Whether the mouse is the player's, or moves over the desktop. It has no part in the legacy scheme.
	void capture(bool on);
	[[nodiscard]] Held held() const { return now_; }
	// For one step. What went down and up since the last one is held in it.
	[[nodiscard]] sim::Input read();
	// What went down until now, as on a page, is not for the player: buttons have to go up before they count again.
	void forget();
	// Whether the player looks through binoculars, which has a speed of its own.
	void steady(bool binoculars) { binoculars_ = binoculars; }
	// Whether the mouse's motion turns the player.
	void aim(bool with) { aims_ = with; }
	[[nodiscard]] Layout &layout() { return layout_; }
	// What was used last.
	[[nodiscard]] Device device() const { return device_; }

private:
	explicit Controls(Layout layout) : layout_(std::move(layout)) {}
	SDL_Gamepad *gamepad_ = nullptr;
	Layout layout_;
	Device device_ = Device::Keyboard;
	Look look_;
	SDL_Window *captured_ = nullptr;  // whose mouse is the player's
	Held now_, tapped_;  // by the events, and what went down since the last step
	Held past_;          // what is down from before forgetting: buttons of the mouse and of the gamepad
	bool binoculars_ = false, aims_ = true;
};

}  // namespace socom::platform
