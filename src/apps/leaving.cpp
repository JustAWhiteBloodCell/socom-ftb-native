#include "leaving.h"

#include <algorithm>
#include <utility>

#include "overlay.h"
#include "platform/window.h"

namespace socom::apps {

namespace {

const char *const kYes = "Yes: Enter, A / cross, or click here";
const char *const kNo = "No: Escape, Backspace, B / circle, Y / triangle, or right click";

enum class Answer { None, Yes, No };

// Held down, nothing answers: what asked may still be down.
Answer answerOf(const SDL_Event &event) {
	if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
		switch (event.key.scancode) {
		case SDL_SCANCODE_RETURN:
		case SDL_SCANCODE_KP_ENTER: return Answer::Yes;
		case SDL_SCANCODE_ESCAPE:
		case SDL_SCANCODE_BACKSPACE: return Answer::No;
		default: return Answer::None;
		}
	}
	if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT) {
		return Answer::No;
	}
	if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
		switch (event.gbutton.button) {
		case SDL_GAMEPAD_BUTTON_SOUTH: return Answer::Yes;
		case SDL_GAMEPAD_BUTTON_EAST:
		case SDL_GAMEPAD_BUTTON_NORTH: return Answer::No;
		default: return Answer::None;
		}
	}
	return Answer::None;
}

}  // namespace

Leaving::Quit Leaving::press(bool onPage) {
	if (onPage) {
		return Quit::Closes;
	}
	open_ = asks_;
	return asks_ ? Quit::Asks : Quit::Leaves;
}

std::vector<std::string> Leaving::lines() const {
	if (!open_) {
		return {};
	}
	auto out = what_;
	out.insert(out.end(), {"", kYes, "", kNo});
	return out;
}

bool Leaving::handle(const SDL_Event &event, std::optional<std::array<float, 2>> at) {
	Answer answer = answerOf(event);
	if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT && at) {
		// Beside both lines it is for nothing: it may be a shot that came too late.
		const auto all = lines();
		const auto line = lineAt(all, (*at)[0], (*at)[1]);
		answer = !line ? Answer::None : all[*line] == kYes ? Answer::Yes : all[*line] == kNo ? Answer::No : Answer::None;
	}
	if (answer != Answer::None) {
		open_ = false;
	}
	return answer == Answer::Yes;
}

std::vector<std::string> deletingSaved(const std::string &name) {
	constexpr std::size_t kLongest = 40;
	return {"Delete the saved profile?", name.empty() ? std::string("(without a name)") : name.substr(0, kLongest), "What is played now stays."};
}

std::optional<std::array<float, 2>> clickedAt(const SDL_Event &event) {
	int width = 0, height = 0;
	SDL_Window *window = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? SDL_GetWindowFromEvent(&event) : nullptr;
	if (window == nullptr || !SDL_GetWindowSize(window, &width, &height)) {
		return std::nullopt;
	}
	const platform::Rect drawn = platform::letterbox({static_cast<std::uint32_t>(std::max(width, 0)), static_cast<std::uint32_t>(std::max(height, 0))});
	if (drawn.width <= 0 || drawn.height <= 0) {
		return std::nullopt;
	}
	return std::array{(event.button.x - static_cast<float>(drawn.x)) * static_cast<float>(render::kPspScreen.width) / static_cast<float>(drawn.width),
					  (event.button.y - static_cast<float>(drawn.y)) * static_cast<float>(render::kPspScreen.height) / static_cast<float>(drawn.height)};
}

}  // namespace socom::apps
