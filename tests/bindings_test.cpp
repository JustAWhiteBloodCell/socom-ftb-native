#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "../src/apps/hud_input.h"
#include "../src/apps/overlay.h"
#include "platform/bindings.h"
#include "platform/controls_page.h"

using namespace socom;
using platform::Action;
using platform::Device;
using platform::Held;
using platform::Look;
using platform::Scheme;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

Held keys(std::initializer_list<SDL_Scancode> codes) {
	Held out;
	for (const SDL_Scancode code : codes) {
		out.keys[code] = true;
	}
	return out;
}

sim::Input read(Scheme scheme, const Held &held) {
	Look look;
	return platform::inputOf(scheme, held, look);
}

// What a key does with one stick, as it did before there was another scheme.
void testLegacy() {
	const auto legacy = [](std::initializer_list<SDL_Scancode> codes) { return read(Scheme::Legacy, keys(codes)); };
	check(legacy({}) == sim::Input{}, "nothing");
	check(legacy({SDL_SCANCODE_W, SDL_SCANCODE_A}) == sim::Input{.stickX = 0, .stickY = 0} && legacy({SDL_SCANCODE_UP, SDL_SCANCODE_LEFT}) == sim::Input{.stickX = 0, .stickY = 0}, "up and left");
	check(legacy({SDL_SCANCODE_S, SDL_SCANCODE_D}) == sim::Input{.stickX = 255, .stickY = 255} && legacy({SDL_SCANCODE_A, SDL_SCANCODE_D}) == sim::Input{}, "down and right, and both");
	check(legacy({SDL_SCANCODE_Q}) == sim::Input{.stickX = 0, .strafe = true} && legacy({SDL_SCANCODE_E}) == sim::Input{.stickX = 255, .strafe = true}, "aside");
	check(legacy({SDL_SCANCODE_V, SDL_SCANCODE_Q}) == sim::Input{.strafe = true, .mode = true} && legacy({SDL_SCANCODE_V, SDL_SCANCODE_E}) == sim::Input{.mode = true}, "with the wheel");
	check(legacy({SDL_SCANCODE_LSHIFT, SDL_SCANCODE_C, SDL_SCANCODE_F, SDL_SCANCODE_SPACE, SDL_SCANCODE_R, SDL_SCANCODE_G}) ==
			  sim::Input{.lock = true, .stance = true, .freeLook = true, .fire = true, .reload = true, .circle = true}, "the others");
	Held pad;
	pad.axes[SDL_GAMEPAD_AXIS_LEFTX] = 32767;
	pad.axes[SDL_GAMEPAD_AXIS_LEFTY] = -32768;
	pad.axes[SDL_GAMEPAD_AXIS_RIGHTX] = pad.axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] = 32767;
	pad.mouse = 0xFF;
	check(read(Scheme::Legacy, pad) == sim::Input{.stickX = 255, .stickY = 0}, "a stick, and neither the other, the triggers nor the mouse");
	const std::pair<SDL_GamepadButton, sim::Input> buttons[]{{SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, {.strafe = true}}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, {.lock = true}},
		{SDL_GAMEPAD_BUTTON_NORTH, {.stance = true}}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, {.freeLook = true}}, {SDL_GAMEPAD_BUTTON_SOUTH, {.fire = true}},
		{SDL_GAMEPAD_BUTTON_WEST, {.reload = true}}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, {.mode = true}}, {SDL_GAMEPAD_BUTTON_EAST, {.circle = true}}};
	for (const auto &[button, input] : buttons) {
		Held one;
		one.buttons = std::uint64_t{1} << button;
		check(read(Scheme::Legacy, one) == input, "button " + std::to_string(button));
	}
}

void testModern() {
	const auto modern = [](std::initializer_list<SDL_Scancode> codes) { return read(Scheme::Modern, keys(codes)); };
	check(modern({}) == sim::Input{.twoSticks = true}, "nothing");
	check(modern({SDL_SCANCODE_W, SDL_SCANCODE_D}) == sim::Input{.stickX = 255, .stickY = 0, .twoSticks = true} && modern({SDL_SCANCODE_F}) == modern({}), "goes by W A S D");
	check(modern({SDL_SCANCODE_UP, SDL_SCANCODE_LEFT}) == sim::Input{.stickX = 0, .stickY = 0, .twoSticks = true}, "and by the arrows, as a Steam Deck's stick may come");
	check(modern({SDL_SCANCODE_V, SDL_SCANCODE_Q}) == sim::Input{.strafe = true, .mode = true, .twoSticks = true}, "the first weapon of the wheel");
	Held held;
	held.mouse = SDL_BUTTON_LMASK | SDL_BUTTON_RMASK;
	check(read(Scheme::Modern, held) == sim::Input{.lock = true, .fire = true, .twoSticks = true}, "the mouse's buttons");
	held = {};
	held.axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] = 20000;
	held.axes[SDL_GAMEPAD_AXIS_LEFT_TRIGGER] = 10000;
	check(read(Scheme::Modern, held) == sim::Input{.fire = true, .twoSticks = true}, "a trigger, once it is pulled");

	Look look;
	look.mouse(100, -50);
	const auto first = platform::inputOf(Scheme::Modern, {}, look), second = platform::inputOf(Scheme::Modern, {}, look);
	check(first.lookX == 800 && first.lookY == 400 && second.lookX == 0 && second.lookY == 0, "the mouse, for one step");
	look.mouse(100000, 0);
	check(platform::inputOf(Scheme::Modern, {}, look).lookX == 32767, "no more than a step takes");
	look.mouse(100, 100);
	(void)platform::inputOf(Scheme::Legacy, {}, look);
	check(look.x == 0 && look.y == 0, "the mouse has no part in the legacy scheme");

	held = {};
	const auto after = [&](std::int16_t x, std::int16_t y, int steps) {
		held.axes[SDL_GAMEPAD_AXIS_RIGHTX] = x;
		held.axes[SDL_GAMEPAD_AXIS_RIGHTY] = y;
		Look own;
		std::array<int, 2> sum{};
		for (int i = 0; i < steps; ++i) {
			const auto input = platform::inputOf(Scheme::Modern, held, own);
			sum[0] += input.lookX;
			sum[1] += input.lookY;
		}
		return sum;
	};
	const auto full = after(32767, -32768, 60), slow = after(8000, 0, 600), none = after(4000, -4000, 600);
	check(std::abs(full[0] - 20000) <= 3 && std::abs(full[1] - 13000) <= 3, "all the way, 200 and 130 degrees a second");
	check(slow[0] > 0 && slow[0] < 600 * 10 && slow[1] == 0 && none == std::array<int, 2>{}, "slowly, also less than a hundredth in a step, and not at rest");
	check(after(-32768, 32767, 60)[0] == -full[0], "both ways alike");
}

void testTable() {
	for (const Scheme scheme : {Scheme::Modern, Scheme::Legacy}) {
		platform::Layout layout(scheme);
		std::set<Action> all;
		for (const platform::Binding &one : layout.rows()) {
			all.insert(one.action);
			check(!platform::nameOf(one.action, scheme).empty() && platform::nameOf(one.action, scheme).size() <= 17 && !platform::nameOf(one.source).empty(), "named");
		}
		for (const Device device : {Device::Keyboard, Device::Gamepad}) {
			const auto lines = platform::ControlsPage(layout).lines(device);
			check(lines.size() <= 28 && std::ranges::all_of(lines, [](const std::string &line) { return line.size() <= 76; }), "the help fits");
			std::string text;
			for (const std::string &line : lines) {
				text += line + "\n";
				check(std::ranges::all_of(line, [](char c) { return apps::signOf(c) != apps::signOf('\x01'); }), "each letter has its sign: " + line);
			}
			for (const platform::Binding &one : layout.rows()) {
				if (one.source.device() == device) {
					check(text.contains(platform::nameOf(one.action, scheme)), "told: " + std::string(platform::nameOf(one.action, scheme)));
				}
			}
			check(!platform::hint(scheme, device).starts_with(":"), "how to see it");
		}
		check(all.contains(Action::Look) == (scheme == Scheme::Modern) && all.contains(Action::LookAround) == (scheme == Scheme::Legacy), "of its scheme");
	}
}

void testPages() {
	apps::HudInput pages;
	SDL_Event event{};
	event.type = SDL_EVENT_KEY_DOWN;
	event.key.scancode = SDL_SCANCODE_TAB;
	const auto press = [&] {
		for (const Action action : platform::actionsOf(Scheme::Modern, event)) {
			pages.press(action);
		}
	};
	press();
	check(pages.takeMap() && !pages.takeMap() && !pages.takePause(), "the map, once");
	event.key.repeat = true;
	press();
	check(!pages.takeMap(), "not again while held");
	event = {};
	event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
	event.gbutton.button = SDL_GAMEPAD_BUTTON_EAST;
	press();
	check(pages.takeTeam() && pages.read(Scheme::Modern, {}).pressed == ui::kCircle && pages.read(Scheme::Modern, {}).pressed == 0, "one button, two things");
	const auto moved = pages.read(Scheme::Modern, keys({SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_E}));
	check(moved.right == -1 && moved.down == 1 && moved.zoomIn && !moved.zoomOut && pages.read(Scheme::Modern, keys({SDL_SCANCODE_DOWN})).down == 0, "the map moves");
	event = {};
	check(platform::actionsOf(Scheme::Modern, event).empty(), "other events");
}

}  // namespace

int main() {
	testLegacy();
	testModern();
	testTable();
	testPages();
	std::printf(failures == 0 ? "ok\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
