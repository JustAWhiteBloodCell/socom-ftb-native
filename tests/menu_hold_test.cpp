// Buttons that are held in the menus.
#include <cstdio>
#include <string>
#include <vector>

#include "apps/menu_input.h"
#include "ui/repeat.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

// At which steps something is pressed again.
std::vector<int> again(ui::Repeat &repeat, std::uint32_t held, int steps) {
	std::vector<int> out;
	for (int i = 0; i < steps; ++i) {
		if (repeat.step(held) == held) {
			out.push_back(i);
		}
	}
	return out;
}

void testRepeat() {
	ui::Repeat repeat;
	check(again(repeat, ui::kDown, 50) == std::vector{24, 32, 40, 48}, "after a while, and then often");
	check(repeat.step(0) == 0 && again(repeat, ui::kDown, 24).empty(), "from the start when it was let go");
	check(again(repeat, ui::kUp, 25) == std::vector{24}, "another direction");
	for (int i = 0; i < 100; ++i) {
		check(repeat.step(ui::kCross | ui::kStart) == 0, "other buttons only once");
	}
	check(again(repeat, ui::kLeft, 25).size() == 1, "and after them");
}

void testReleased() {
	const auto key = [](std::uint32_t type, SDL_Keycode code) {
		SDL_Event event{};
		event.type = type;
		event.key.key = code;
		return event;
	};
	check(apps::menuReleased(key(SDL_EVENT_KEY_UP, SDLK_DOWN)) == ui::kDown && apps::menuReleased(key(SDL_EVENT_KEY_UP, SDLK_Z)) == ui::kCircle, "keys, the second ones too");
	check(apps::menuReleased(key(SDL_EVENT_KEY_DOWN, SDLK_DOWN)) == 0 && apps::menuReleased(key(SDL_EVENT_KEY_UP, SDLK_P)) == 0, "not what is pressed, nor other keys");
	SDL_Event pad{};
	pad.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
	pad.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_LEFT;
	check(apps::menuReleased(pad) == ui::kLeft, "a gamepad");
}

}  // namespace

int main() {
	testRepeat();
	testReleased();
	return failures == 0 ? 0 : 1;
}
