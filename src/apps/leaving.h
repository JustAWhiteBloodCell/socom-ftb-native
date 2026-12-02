#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace socom::apps {

// The question before the player's key to quit ends something. As lines of text, for layOut.
class Leaving {
public:
	// asks: not where what is pressed was made up, which nobody would answer. what: what is asked, and what it comes to.
	Leaving(bool asks, std::vector<std::string> what) : asks_(asks), what_(std::move(what)) {}

	enum class Quit { Closes, Asks, Leaves };
	// The key was pressed. onPage: something is open that it closes instead.
	[[nodiscard]] Quit press(bool onPage);
	// Whether it is asked, and all else waits.
	[[nodiscard]] bool open() const { return open_; }
	// An event while it is open. at: where a click was, in pixels of the PSP's screen. Whether the player leaves; staying closes it.
	[[nodiscard]] bool handle(const SDL_Event &event, std::optional<std::array<float, 2>> at);
	[[nodiscard]] std::vector<std::string> lines() const;

private:
	bool asks_, open_ = false;
	std::vector<std::string> what_;
};

// What is asked before the saved profile is deleted, as the PSP's dialog asks: a profile of that name. Ours in its words.
[[nodiscard]] std::vector<std::string> deletingSaved(const std::string &name);

// Where a click was in its window, in pixels of the PSP's screen.
[[nodiscard]] std::optional<std::array<float, 2>> clickedAt(const SDL_Event &event);

}  // namespace socom::apps
