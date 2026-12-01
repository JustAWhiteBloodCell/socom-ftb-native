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

void testHeld() {
	const platform::Layout layout(platform::Scheme::Menus);
	platform::Held held;
	check(apps::menuHeld(layout, held) == 0, "nothing");
	held.keys[SDL_SCANCODE_DOWN] = held.keys[SDL_SCANCODE_Z] = held.keys[SDL_SCANCODE_P] = true;
	held.buttons = std::uint64_t{1} << SDL_GAMEPAD_BUTTON_DPAD_LEFT;
	check(apps::menuHeld(layout, held) == (ui::kDown | ui::kCircle | ui::kLeft), "keys, the second ones too, and a gamepad");
}

}  // namespace

int main() {
	testRepeat();
	testHeld();
	return failures == 0 ? 0 : 1;
}
