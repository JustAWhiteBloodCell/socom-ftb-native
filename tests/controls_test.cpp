// Keys, mouse and a gamepad, through SDL as far as it goes without a desktop, and the player's own bindings.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "../src/apps/hud_input.h"
#include "../src/apps/leaving.h"
#include "../src/apps/menu_input.h"
#include "../src/apps/overlay.h"
#include "platform/controls.h"
#include "platform/controls_page.h"

using namespace socom;
using platform::Action;
using platform::ControlsPage;
using platform::Device;
using platform::Held;
using platform::Layout;
using platform::Look;
using platform::Scheme;
using platform::Source;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

constexpr Source key(SDL_Scancode code) { return {Source::Kind::Key, code}; }
constexpr Source click(int button) { return {Source::Kind::MouseButton, button}; }
constexpr Source pad(SDL_GamepadButton code) { return {Source::Kind::Button, code}; }

SDL_Event keyEvent(SDL_Scancode code, bool down) {
	SDL_Event out{};
	out.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	out.key.scancode = code;
	out.key.down = down;
	return out;
}

SDL_Event clickEvent(Uint8 button, bool down) {
	SDL_Event out{};
	out.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	out.button.button = button;
	out.button.down = down;
	return out;
}

SDL_Event motionEvent(float right, float down, SDL_MouseButtonFlags buttons = 0) {
	SDL_Event out{};
	out.type = SDL_EVENT_MOUSE_MOTION;
	out.motion.xrel = right;
	out.motion.yrel = down;
	out.motion.state = buttons;
	return out;
}

SDL_Event wheelEvent(float up) {
	SDL_Event out{};
	out.type = SDL_EVENT_MOUSE_WHEEL;
	out.wheel.y = up;
	return out;
}

SDL_Event padEvent(SDL_GamepadButton button) {
	SDL_Event out{};
	out.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
	out.gbutton.button = static_cast<Uint8>(button);
	out.gbutton.down = true;
	return out;
}

// All that goes the whole way, through SDL's queue.
void pass(platform::Controls &controls, std::vector<Action> *begun = nullptr) {
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		const auto actions = controls.handle(event);
		if (begun != nullptr) {
			begun->insert(begun->end(), actions.begin(), actions.end());
		}
	}
}

void push(std::initializer_list<SDL_Event> events) {
	for (SDL_Event event : events) {
		check(SDL_PushEvent(&event), "pushed");
	}
}

bool has(const Layout &layout, Action action, Source source) {
	return std::ranges::find(layout.rows(), platform::Binding{action, source}) != layout.rows().end();
}

std::size_t countOf(const Layout &layout, Action action) {
	return static_cast<std::size_t>(std::ranges::count(layout.rows(), action, &platform::Binding::action));
}

void testBinding() {
	for (const Scheme scheme : {Scheme::Modern, Scheme::Legacy, Scheme::Menus}) {
		Layout layout(scheme);
		// What it has at first, as layout changes.
		const Layout usual(scheme);
		for (const platform::Binding &row : usual.rows()) {
			if (Layout::changeable(row.action)) {
				check(layout.bind(row.action, row.source), "what it has can be given again");
			}
		}
		check(std::ranges::is_sorted(layout.rows(), {}, &platform::Binding::action), "in order");
	}
	Layout layout(Scheme::Modern);
	check(layout.bind(Action::Fire, key(SDL_SCANCODE_K)) && has(layout, Action::Fire, key(SDL_SCANCODE_K)) && !has(layout, Action::Fire, key(SDL_SCANCODE_SPACE)) && has(layout, Action::Fire, click(SDL_BUTTON_LEFT)) && has(layout, Action::Fire, pad(SDL_GAMEPAD_BUTTON_SOUTH)),
		  "a key in place of keys");
	check(has(layout, Action::Center, key(SDL_SCANCODE_SPACE)), "on pages it is something else");
	check(layout.bind(Action::Stance, key(SDL_SCANCODE_K)) && !has(layout, Action::Fire, key(SDL_SCANCODE_K)) && countOf(layout, Action::Fire) == 3, "taken from another");
	check(layout.bind(Action::Save, key(SDL_SCANCODE_RETURN)) && !has(layout, Action::Choose, key(SDL_SCANCODE_RETURN)), "taken from a page, by what is for both");
	const Layout before = layout;
	check(!layout.bind(Action::Fire, key(SDL_SCANCODE_F2)) && !layout.bind(Action::Fire, key(SDL_SCANCODE_ESCAPE)) && !layout.bind(Action::Fire, pad(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) && !layout.bind(Action::Help, key(SDL_SCANCODE_K)) && layout == before,
		  "the way to the page stays");
	layout.reset(Action::Fire, Device::Keyboard);
	check(has(layout, Action::Fire, key(SDL_SCANCODE_SPACE)) && countOf(layout, Action::Fire) == 4, "as at first");
	layout.clear(Action::Fire, Device::Gamepad);
	layout.clear(Action::Help, Device::Keyboard);
	check(countOf(layout, Action::Fire) == 2 && has(layout, Action::Help, key(SDL_SCANCODE_F2)), "taken away, but not what stays");
	Held held;
	held.keys[SDL_SCANCODE_K] = true;
	Look look;
	check(platform::inputOf(layout, held, look) == sim::Input{.stance = true, .twoSticks = true}, "and it is what counts");
}

void testFile() {
	const auto directory = std::filesystem::temp_directory_path() / ("socom-controls-" + std::to_string(SDL_rand_bits()));
	const auto file = directory / "below" / "controls.conf";
	Layout modern(Scheme::Modern), legacy(Scheme::Legacy);
	check(platform::readLayout(file, Scheme::Modern) == modern, "no file");
	check(modern.bind(Action::Fire, {Source::Kind::Trigger, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}) && modern.bind(Action::Map, key(SDL_SCANCODE_COMMA)) && modern.bind(Action::Reload, click(4)), "changed");
	modern.clear(Action::Stance, Device::Keyboard);
	modern.speeds = {15, 7, 3};
	modern.assist = sim::Assist::Light;
	legacy.speeds.stick = 1;
	legacy.assist = sim::Assist::Off;
	check(legacy.bind(Action::StepLeft, key(SDL_SCANCODE_LCTRL)), "the other too");
	check(platform::writeLayout(file, modern).empty() && platform::writeLayout(file, legacy).empty() && platform::writeLayout(file, modern).empty(), "kept");
	check(platform::readLayout(file, Scheme::Modern) == modern && platform::readLayout(file, Scheme::Legacy) == legacy, "and read, each its own");
	std::filesystem::remove_all(directory);

	const auto read = [](const std::string &text) {
		Layout out(Scheme::Modern);
		out.read(text);
		return out;
	};
	const Layout usual(Scheme::Modern);
	for (const std::string bad : {"", "\n\n=", "modern.", "modern.=", "modern.nothing=key4", "modern.help=key4", "modern.quit=", "legacy.fire=key4", "fire=key4", "modern.step-left=key4", "modern.mouse-speed=0", "modern.mouse-speed=41", "modern.mouse-speed=-3",
							  "modern.mouse-speed=99999999999", "modern.mouse-speed=1x", "modern.stick-speed=", "modern.aim-assist=strong", "modern.aim-assist=", "legacy.aim-assist=off"}) {
		check(read(bad) == usual, "left as it is: " + bad);
	}
	Layout none = usual;
	none.clear(Action::Fire, Device::Keyboard);
	none.clear(Action::Fire, Device::Gamepad);
	for (const std::string bad : {"", "key", "key0", "key3", "key512", "key-4", "key99999999999999", "mouse0", "mouse9", "mouse33", "button-1", "button64", "button26", "trigger0", "trigger6", "stick0", "wheel0", "wheel3", "key41", "key59", "button8", "K"}) {
		check(read("modern.fire=" + std::string(bad) + "\r\n") == none, "no source: " + std::string(bad));
	}
	const Layout twice = read("modern.fire=key14 key14\nmodern.fire=key15\nmodern.stance=key14 key16");
	check(has(twice, Action::Fire, key(SDL_SCANCODE_K)) && countOf(twice, Action::Fire) == 1 && has(twice, Action::Stance, key(SDL_SCANCODE_M)) && countOf(twice, Action::Stance) == 1, "the first has it");
	check(!has(read("modern.picture=key4"), Action::Left, key(SDL_SCANCODE_A)), "what is told goes before what is not");
	std::string long_ = "modern.fire=";
	for (int i = 0; i < 5000; ++i) {
		long_ += "key" + std::to_string(4 + i % 30) + " ";
	}
	check(countOf(read(long_), Action::Fire) <= 8, "no more than a few");
	// Whatever is in a file, it can be written and read again.
	Uint64 chance = 1;
	for (int i = 0; i < 300; ++i) {
		std::string text = modern.write();
		for (int n = 0; n < 20; ++n) {
			text[static_cast<std::size_t>(SDL_rand_r(&chance, static_cast<Sint32>(text.size())))] = static_cast<char>(SDL_rand_r(&chance, 256));
		}
		const Layout damaged = read(text);
		Layout again(Scheme::Modern);
		again.read(damaged.write());
		check(has(damaged, Action::Help, key(SDL_SCANCODE_F2)) && again.speeds == damaged.speeds && again.rows().size() == damaged.rows().size(), "damaged, and still whole");
	}
}

void testTaps() {
	auto controls = platform::Controls::create(Scheme::Modern);
	check(controls.has_value(), "made");
	if (!controls) {
		return;
	}
	pass(*controls);
	std::vector<Action> begun;
	push({keyEvent(SDL_SCANCODE_SPACE, true), keyEvent(SDL_SCANCODE_SPACE, false)});
	pass(*controls, &begun);
	check(begun == std::vector{Action::Fire, Action::Center}, "what begins");
	check(controls->read().fire && !controls->read().fire, "a key that is down and up between two steps, for one");
	push({keyEvent(SDL_SCANCODE_W, true)});
	pass(*controls);
	check(controls->read().stickY == 0 && controls->read().stickY == 0, "held");
	push({keyEvent(SDL_SCANCODE_W, false)});
	pass(*controls);
	check(controls->read().stickY == 128, "and not any more");
	push({keyEvent(SDL_SCANCODE_SPACE, true), keyEvent(SDL_SCANCODE_SPACE, false)});
	pass(*controls);
	controls->forget();
	check(!controls->read().fire, "forgotten");
	push({keyEvent(SDL_SCANCODE_W, true)});
	SDL_Event lost{};
	lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
	push({lost});
	pass(*controls);
	check(controls->read().stickY == 128, "not while another window has the keys");
}

void testMouse() {
	SDL_Window *window = SDL_CreateWindow("test", 960, 544, 0);
	check(window != nullptr, "a window");
	if (window == nullptr) {
		return;
	}
	SDL_ShowWindow(window);
	SDL_RaiseWindow(window);
	SDL_PumpEvents();
	check(SDL_GetKeyboardFocus() == window, "has the keys, so the mouse can be taken");
	for (const Scheme scheme : {Scheme::Modern, Scheme::Legacy}) {
		auto controls = platform::Controls::create(scheme);
		pass(*controls);
		push({motionEvent(100, -50), clickEvent(SDL_BUTTON_LEFT, true), wheelEvent(1)});
		pass(*controls);
		const auto before = controls->read();
		check(!before.fire && before.lookX == 0 && !before.zoomIn, "not the player's yet");
		controls->capture(true);
		check(SDL_GetWindowRelativeMouseMode(window) == (scheme == Scheme::Modern), "taken, if it is of the scheme");
		check(!controls->read().fire, "a click from before does not count");
		push({clickEvent(SDL_BUTTON_LEFT, false), motionEvent(100, -50), clickEvent(SDL_BUTTON_LEFT, true), clickEvent(SDL_BUTTON_LEFT, false)});
		pass(*controls);
		const auto input = controls->read();
		check(scheme == Scheme::Modern ? input.fire && input.lookX == 800 && input.lookY == 400 : input == sim::Input{}, "a short click, and looking");
		if (scheme == Scheme::Modern) {
			controls->layout().speeds = {20, 10, 5};
			push({motionEvent(100, 0)});
			pass(*controls);
			check(controls->read().lookX == 1600, "twice as fast");
			sim::Player player;
			player.binoculars = true;
			controls->steady(player);
			push({motionEvent(100, 0)});
			pass(*controls);
			check(controls->read().lookX == 800, "half of that with binoculars");
			player.zoom = 3;
			controls->steady(player);
			push({motionEvent(100, 0), wheelEvent(1)});
			pass(*controls);
			const auto near = controls->read();
			check(near.lookX > 90 && near.lookX < 105 && near.zoomIn && !near.zoomOut, "slower the nearer, and the wheel zooms");
			push({wheelEvent(-1)});
			pass(*controls);
			check(controls->read().zoomOut && !controls->read().zoomOut, "for one step");
			player.zoom = 99;
			controls->steady(player);
			player.binoculars = false;
			player.scope = 2;
			player.nearer = 4;
			controls->steady(player);
			push({motionEvent(100, 0)});
			pass(*controls);
			check(controls->read().lookX == 400, "a scope too");
			player.scope = 1;
			controls->steady(player);
			push({motionEvent(100, 0)});
			pass(*controls);
			check(controls->read().lookX == 1600, "not by its first step");
			player.scope = 0;
			controls->steady(player);
			controls->aim(false);
			push({motionEvent(100, 0)});
			pass(*controls);
			check(controls->read().lookX == 0, "not while it chooses");
			controls->aim(true);
			push({clickEvent(SDL_BUTTON_LEFT, true)});
			pass(*controls);
			controls->forget();
			check(!controls->read().fire && !controls->read().fire, "held from a page, it is not for the player");
			push({clickEvent(SDL_BUTTON_LEFT, false), clickEvent(SDL_BUTTON_LEFT, true)});
			pass(*controls);
			check(controls->read().fire && controls->read().fire, "pressed again, it is");
		}
		controls->capture(false);
		check(!SDL_GetWindowRelativeMouseMode(window), "given back");
		check(!controls->read().fire, "with what was held");
	}
	SDL_DestroyWindow(window);
}

void testGamepad() {
	SDL_VirtualJoystickDesc about;
	SDL_INIT_INTERFACE(&about);
	about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	about.naxes = SDL_GAMEPAD_AXIS_COUNT;
	about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	auto controls = platform::Controls::create(Scheme::Modern);
	const SDL_JoystickID id = SDL_AttachVirtualJoystick(&about);
	check(id != 0, std::string("a gamepad that is none: ") + SDL_GetError());
	SDL_Joystick *joystick = SDL_OpenJoystick(id);
	if (!controls || joystick == nullptr) {
		check(false, "opened");
		return;
	}
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
	std::vector<Action> begun;
	const auto update = [&] {
		SDL_UpdateJoysticks();
		begun.clear();
		pass(*controls, &begun);
	};
	update();
	update();
	check(controls->read() == sim::Input{.twoSticks = true}, "at rest");
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
	update();
	check(begun == std::vector{Action::Fire, Action::Choose} && controls->device() == Device::Gamepad, "a button");
	check(controls->read().fire && controls->read().fire, "held");
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, false);
	update();
	check(!controls->read().fire, "and not any more");
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_NORTH, true);
	SDL_UpdateJoysticks();
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_NORTH, false);
	update();
	check(controls->read().stance && !controls->read().stance, "down and up between two steps");
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 20000);
	update();
	check(begun == std::vector{Action::Fire} && controls->read().fire, "a trigger");
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
	update();
	check(begun.empty() && controls->read().fire, "pulled further, not again");
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
	update();
	check(!controls->read().fire, "let go");
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, -32768);
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, 32767);
	update();
	const auto input = controls->read();
	check(input.stickY == 0 && input.lookX > 300 && input.lookY == 0, "both sticks");
	sim::Player player;
	player.binoculars = true;
	controls->steady(player);
	const auto slow = controls->read().lookX;
	check(std::abs(2 * slow - input.lookX) <= 2, "the right one slower with binoculars");
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_UP, true);
	update();
	check(controls->read().zoomIn && !controls->read().zoomOut, "the pad zooms");
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_EAST, true);
	update();
	SDL_CloseJoystick(joystick);
	SDL_DetachVirtualJoystick(id);
	update();
	check(controls->read() == sim::Input{.twoSticks = true} && controls->device() == Device::Keyboard, "gone, with all that it held");
}

// Controls made after a gamepad was plugged in, whose event others read, as a mission's are after the menus.
void testGamepadBefore() {
	SDL_VirtualJoystickDesc about;
	SDL_INIT_INTERFACE(&about);
	about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	about.naxes = SDL_GAMEPAD_AXIS_COUNT;
	about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	check(SDL_InitSubSystem(SDL_INIT_GAMEPAD), "gamepads");
	const SDL_JoystickID id = SDL_AttachVirtualJoystick(&about);
	SDL_Joystick *joystick = SDL_OpenJoystick(id);
	{
		auto menus = platform::Controls::create(Scheme::Menus);
		SDL_UpdateJoysticks();
		if (menus) {
			pass(*menus);
		}
	}
	auto controls = platform::Controls::create(Scheme::Modern);
	if (!controls || joystick == nullptr) {
		check(false, "opened");
		return;
	}
	SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, -32768);
	SDL_UpdateJoysticks();
	pass(*controls);
	check(controls->read().stickY == 0, "the stick of a gamepad that was there before");
	SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
	SDL_UpdateJoysticks();
	pass(*controls);
	check(controls->read().fire && controls->device() == Device::Gamepad, "and its buttons");
	SDL_CloseJoystick(joystick);
	SDL_DetachVirtualJoystick(id);
	SDL_UpdateJoysticks();
	pass(*controls);
	SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

void testPage() {
	Layout layout(Scheme::Modern);
	ControlsPage page(layout);
	const auto press = [&](const SDL_Event &event) { return page.handle(event); };
	const auto down = [&](SDL_Scancode code) { return press(keyEvent(code, true)); };
	const auto shown = [&](const std::string &text) { return std::ranges::any_of(page.lines(), [&](const std::string &line) { return line.contains(text); }); };
	check(shown("+Mouse speed") && shown("100%"), "begins with the speed");
	(void)down(SDL_SCANCODE_RIGHT);
	(void)down(SDL_SCANCODE_RIGHT);
	(void)down(SDL_SCANCODE_LEFT);
	check(layout.speeds.mouse == 11 && shown("110%") && page.takeChanged() && !page.takeChanged(), "faster");
	for (int i = 0; i < 100; ++i) {
		(void)down(SDL_SCANCODE_LEFT);
	}
	check(layout.speeds.mouse == platform::Speeds::kLeast, "no slower than it goes");
	(void)down(SDL_SCANCODE_DELETE);
	check(layout.speeds.mouse == 10, "as at first");
	const auto to = [&](const std::string &name, SDL_Event step = wheelEvent(-1)) {
		for (int i = 0; i < 80 && !shown("+" + name); ++i) {
			(void)press(step);
		}
		check(shown("+" + name), "found: " + name);
	};
	to("Aim assist");
	check(shown("As in the game"), "the aim assist, as the game's at first");
	for (int i = 0; i < 3; ++i) {
		(void)down(SDL_SCANCODE_LEFT);
	}
	check(layout.assist == sim::Assist::Off && shown("Off") && page.takeChanged(), "less, to none");
	(void)down(SDL_SCANCODE_RIGHT);
	check(layout.assist == sim::Assist::Light && shown("Light"), "light");
	(void)down(SDL_SCANCODE_DELETE);
	check(layout.assist == sim::Assist::Game && page.takeChanged(), "as at first");
	to("Fire, throw");
	(void)down(SDL_SCANCODE_RETURN);
	check(shown("press it"), "waits");
	(void)down(SDL_SCANCODE_ESCAPE);
	check(!shown("press it") && layout == Layout(Scheme::Modern), "or not");
	(void)page.takeChanged();
	(void)press(clickEvent(SDL_BUTTON_LEFT, true));
	(void)press(padEvent(SDL_GAMEPAD_BUTTON_WEST));
	check(shown("press it"), "not of the other device");
	(void)press(clickEvent(SDL_BUTTON_RIGHT, true));
	check(has(layout, Action::Fire, click(SDL_BUTTON_RIGHT)) && !has(layout, Action::Lock, click(SDL_BUTTON_RIGHT)) && page.takeChanged(), "a button of the mouse");
	(void)down(SDL_SCANCODE_RETURN);
	(void)down(SDL_SCANCODE_UP);
	check(has(layout, Action::Fire, key(SDL_SCANCODE_UP)) && has(layout, Action::Up, key(SDL_SCANCODE_UP)), "a key that the page itself has");
	(void)down(SDL_SCANCODE_BACKSPACE);
	check(countOf(layout, Action::Fire) == 2 && shown("+Fire, throw       -"), "taken away");
	(void)down(SDL_SCANCODE_RETURN);
	(void)press(wheelEvent(1));
	check(has(layout, Action::Fire, {Source::Kind::Wheel, 1}) && !has(layout, Action::Nearer, {Source::Kind::Wheel, 1}), "the wheel, while it waits");
	to("All as at first");
	(void)down(SDL_SCANCODE_RETURN);
	check(layout == Layout(Scheme::Modern), "all as at first");
	to("These controls");
	(void)down(SDL_SCANCODE_RETURN);
	check(!shown("press it") && shown("cannot be changed"), "the way here stays");
	(void)press(padEvent(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
	check(shown("gamepad"), "the other device, and no more");
	to("Map  ", padEvent(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
	(void)press(padEvent(SDL_GAMEPAD_BUTTON_SOUTH));
	(void)press(padEvent(SDL_GAMEPAD_BUTTON_EAST));
	check(has(layout, Action::Map, pad(SDL_GAMEPAD_BUTTON_EAST)) && !has(layout, Action::Circle, pad(SDL_GAMEPAD_BUTTON_EAST)), "a button of the gamepad");
	(void)press(padEvent(SDL_GAMEPAD_BUTTON_NORTH));
	check(has(layout, Action::Map, pad(SDL_GAMEPAD_BUTTON_BACK)) && !has(layout, Action::Map, pad(SDL_GAMEPAD_BUTTON_EAST)), "as at first");
	(void)press(padEvent(SDL_GAMEPAD_BUTTON_SOUTH));
	SDL_Event pulled{};
	pulled.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
	pulled.gaxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
	pulled.gaxis.value = 5000;
	(void)press(pulled);
	check(shown("press it"), "not pulled enough");
	pulled.gaxis.value = 30000;
	(void)press(pulled);
	check(has(layout, Action::Map, {Source::Kind::Trigger, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}), "a trigger");
	check(press(padEvent(SDL_GAMEPAD_BUTTON_EAST)) == ControlsPage::Result::Closed && down(SDL_SCANCODE_F2) == ControlsPage::Result::Stays && down(SDL_SCANCODE_F2) == ControlsPage::Result::Closed, "closed");
}

void testList() {
	Layout layout(Scheme::Modern);
	ControlsPage page(layout);
	const std::size_t rows = 10;
	check(!page.point(0), "nothing was shown yet");
	auto list = page.list(rows);
	check(list.rows.size() == rows && list.at == 0 && list.rows[0].starts_with("+Mouse speed") && list.keys.size() == 2 && !list.title.empty(), "from its beginning");
	check(page.point(4) && page.list(rows).at == 4 && !page.point(rows), "pointed at");
	(void)page.handle(keyEvent(SDL_SCANCODE_RIGHT, true));
	check(page.list(rows).at == 4, "there is no other column");
	const std::string fifth = page.list(rows).rows[4];
	for (int i = 0; i < 5; ++i) {
		(void)page.handle(keyEvent(SDL_SCANCODE_DOWN, true));
	}
	check(page.list(rows).at == 9 && page.list(rows).rows[4].substr(1) == fifth.substr(1), "to its end, without moving it");
	(void)page.handle(keyEvent(SDL_SCANCODE_DOWN, true));
	check(page.list(rows).at == 9 && page.list(rows).rows[3].substr(1) == fifth.substr(1), "and on, by one");
	(void)page.handle(keyEvent(SDL_SCANCODE_UP, true));
	check(page.list(rows).at == 8, "back, without moving it");
	for (int i = 0; i < 10; ++i) {
		(void)page.handle(keyEvent(SDL_SCANCODE_UP, true));
	}
	check(page.list(rows).rows[rows - 1].starts_with("+All as at first"), "round to the last");
	check(page.point(0), "to another");
	(void)page.handle(keyEvent(SDL_SCANCODE_RETURN, true));
	check(page.waiting() && !page.point(3) && page.list(rows).rows[page.list(rows).at].contains("press it"), "while it waits, it stays");
	(void)page.handle(keyEvent(SDL_SCANCODE_ESCAPE, true));
	for (const Scheme scheme : {Scheme::Modern, Scheme::Legacy}) {
		Layout other(scheme);
		ControlsPage all(other);
		for (const Device device : {Device::Keyboard, Device::Gamepad}) {
			all.show(device);
			const auto whole = all.list(1000);
			check(whole.rows.size() > 30 && std::ranges::all_of(whole.rows, [](const std::string &row) { return row.size() <= 56; }) && std::ranges::all_of(whole.keys, [](const std::string &row) { return row.size() <= 56; }) && whole.title.size() <= 56, "fits the launcher");
		}
	}
}

void testPages() {
	apps::HudInput pages;
	const Layout layout(Scheme::Modern);
	const auto read = [&] { return pages.read(layout, {}); };
	pages.mouse(wheelEvent(1), hud::Page::Playing, 1);
	pages.mouse(clickEvent(SDL_BUTTON_RIGHT, true), hud::Page::Playing, 1);
	check(read().pressed == 0 && !pages.takeMap() && !pages.takePause() && !pages.takeTeam(), "nothing while playing");
	pages.mouse(wheelEvent(-1), hud::Page::Pause, 1);
	pages.mouse(clickEvent(SDL_BUTTON_LEFT, true), hud::Page::Pause, 1);
	check(read().pressed == (ui::kDown | ui::kCross) && read().pressed == 0, "the pause menu");
	pages.mouse(clickEvent(SDL_BUTTON_RIGHT, true), hud::Page::Pause, 1);
	check(pages.takePause(), "closed");
	pages.mouse(wheelEvent(2), hud::Page::Map, 1);
	pages.mouse(motionEvent(30, 10, SDL_BUTTON_LMASK), hud::Page::Map, 0.5f);
	pages.mouse(motionEvent(30, 10), hud::Page::Map, 0.5f);
	const auto map = read();
	check(map.wheel == 2 && map.dragged == std::array{15.f, 5.f} && map.pressed == 0 && read().dragged == std::array{0.f, 0.f}, "the map is dragged and zoomed");
	pages.mouse(clickEvent(SDL_BUTTON_RIGHT, true), hud::Page::Map, 1);
	check(pages.takeMap(), "closed");
	pages.mouse(motionEvent(-20, 5), hud::Page::Team, 1);
	check(read().pressed == 0, "not far enough");
	pages.mouse(motionEvent(-20, 5), hud::Page::Team, 1);
	check(read().pressed == ui::kLeft, "a side of the team menu");
	pages.mouse(motionEvent(0, 60), hud::Page::Team, 0.5f);
	check(read().pressed == ui::kDown, "another");
	pages.mouse(clickEvent(SDL_BUTTON_RIGHT, true), hud::Page::Team, 1);
	check(pages.takeTeam(), "closed");
	Held held;
	held.keys[SDL_SCANCODE_LEFT] = held.keys[SDL_SCANCODE_S] = true;
	const auto legacy = pages.read(Scheme::Legacy, held);
	check(legacy.right == 0 && legacy.down == 1, "what is for pages does not also move the map");
}

void testMenus() {
	const Layout layout(Scheme::Menus);
	const auto pressed = [&](const SDL_Event &event) { return apps::menuButtons(platform::actionsOf(layout, event)); };
	const auto does = [&](const SDL_Event &event) {
		const auto actions = platform::actionsOf(layout, event);
		return actions.size() == 1 ? actions[0] : Action::MenuUp;
	};
	const std::pair<SDL_Scancode, std::uint32_t> keys[]{{SDL_SCANCODE_UP, ui::kUp}, {SDL_SCANCODE_DOWN, ui::kDown}, {SDL_SCANCODE_LEFT, ui::kLeft}, {SDL_SCANCODE_RIGHT, ui::kRight}, {SDL_SCANCODE_X, ui::kCross}, {SDL_SCANCODE_RETURN, ui::kCross}, {SDL_SCANCODE_Z, ui::kCircle}, {SDL_SCANCODE_BACKSPACE, ui::kCircle},
		{SDL_SCANCODE_A, ui::kSquare}, {SDL_SCANCODE_S, ui::kTriangle}, {SDL_SCANCODE_Q, ui::kLeftShoulder}, {SDL_SCANCODE_W, ui::kRightShoulder}, {SDL_SCANCODE_SPACE, ui::kStart}, {SDL_SCANCODE_TAB, ui::kSelect}, {SDL_SCANCODE_K, 0}, {SDL_SCANCODE_M, 0}, {SDL_SCANCODE_R, 0}, {SDL_SCANCODE_F2, 0}};
	for (const auto &[code, button] : keys) {
		SDL_Event event = keyEvent(code, true);
		check(pressed(event) == button, std::string("menus: ") + SDL_GetScancodeName(code));
		event.key.repeat = true;
		check(platform::actionsOf(layout, event).empty(), "once");
	}
	const std::pair<SDL_GamepadButton, std::uint32_t> buttons[]{{SDL_GAMEPAD_BUTTON_DPAD_UP, ui::kUp}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, ui::kDown}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, ui::kLeft}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, ui::kRight},
		{SDL_GAMEPAD_BUTTON_SOUTH, ui::kCross}, {SDL_GAMEPAD_BUTTON_EAST, ui::kCircle}, {SDL_GAMEPAD_BUTTON_WEST, ui::kSquare}, {SDL_GAMEPAD_BUTTON_NORTH, ui::kTriangle}, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, ui::kLeftShoulder},
		{SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, ui::kRightShoulder}, {SDL_GAMEPAD_BUTTON_START, ui::kStart}, {SDL_GAMEPAD_BUTTON_BACK, ui::kSelect}, {SDL_GAMEPAD_BUTTON_GUIDE, 0}};
	for (const auto &[code, button] : buttons) {
		check(pressed(padEvent(code)) == button, "menus: button " + std::to_string(code));
	}
	check(pressed(clickEvent(SDL_BUTTON_LEFT, true)) == ui::kCross && pressed(clickEvent(SDL_BUTTON_RIGHT, true)) == ui::kCircle && pressed(clickEvent(SDL_BUTTON_MIDDLE, true)) == 0 && pressed(clickEvent(SDL_BUTTON_LEFT, false)) == 0, "menus: clicks");
	check(pressed(wheelEvent(1)) == ui::kUp && pressed(wheelEvent(-0.5f)) == ui::kDown && pressed(wheelEvent(0)) == 0 && pressed(motionEvent(5, 5)) == 0, "menus: the wheel");
	check(does(keyEvent(SDL_SCANCODE_F2, true)) == Action::Help && does(padEvent(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) == Action::Help && does(keyEvent(SDL_SCANCODE_ESCAPE, true)) == Action::Quit && does(keyEvent(SDL_SCANCODE_R, true)) == Action::MenuRestart && does(keyEvent(SDL_SCANCODE_M, true)) == Action::Picture,
		  "menus: what is for the program");

	Layout mine(Scheme::Menus);
	check(mine.bind(Action::MenuCross, key(SDL_SCANCODE_M)) && !has(mine, Action::Picture, key(SDL_SCANCODE_M)) && has(mine, Action::MenuCross, click(SDL_BUTTON_LEFT)) && !mine.bind(Action::MenuUp, key(SDL_SCANCODE_F2)) && !mine.bind(Action::MenuUp, key(SDL_SCANCODE_ESCAPE)), "menus: changed");
	Layout back(Scheme::Menus), modern(Scheme::Modern), legacy(Scheme::Legacy);
	back.read(mine.write());
	modern.read(mine.write());
	legacy.read(mine.write());
	check(back == mine && modern == Layout(Scheme::Modern) && legacy == Layout(Scheme::Legacy) && !mine.write().contains("speed"), "menus: kept apart from missions");
	back.read("menus.fire=key4\nmenus.help=key4");
	check(back == mine, "menus: nothing of missions");

	// Held, by what is bound and not by what was pressed.
	auto controls = platform::Controls::create(mine);
	pass(*controls);
	push({keyEvent(SDL_SCANCODE_DOWN, true), keyEvent(SDL_SCANCODE_M, true), clickEvent(SDL_BUTTON_LEFT, true), wheelEvent(1)});
	std::vector<Action> begun;
	pass(*controls, &begun);
	check(apps::menuButtons(begun) == (ui::kDown | ui::kCross | ui::kUp) && apps::menuHeld(controls->layout(), controls->held()) == (ui::kDown | ui::kCross), "menus: held keys, but no clicks and no wheel");
	push({keyEvent(SDL_SCANCODE_DOWN, false), clickEvent(SDL_BUTTON_LEFT, false)});
	pass(*controls);
	check(apps::menuHeld(controls->layout(), controls->held()) == ui::kCross, "menus: let go");
	for (const Device device : {Device::Keyboard, Device::Gamepad}) {
		const auto lines = ControlsPage(mine).lines(device);
		check(lines.size() <= 28 && std::ranges::all_of(lines, [](const std::string &line) { return line.size() <= 76 && std::ranges::all_of(line, [](char c) { return apps::signOf(c) != apps::signOf('\x01'); }); }), "menus: the page fits");
	}
}

void testLeaving() {
	using apps::Leaving;
	using Quit = Leaving::Quit;
	const std::vector<std::string> what{"Quit?", "All is lost."};
	// What a program does: the layout says that a key quits, and then the question has the events. How it ended.
	enum class End { Asked, Stayed, Left };
	auto controls = platform::Controls::create(Layout(Scheme::Modern));
	const auto run = [&](std::vector<SDL_Event> events, bool asks = true, bool onPage = false) {
		Leaving leaving(asks, what);
		SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		for (SDL_Event event : events) {
			check(SDL_PushEvent(&event), "pushed");
		}
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			const auto actions = controls->handle(event);
			if (leaving.open()) {
				if (leaving.handle(event, std::nullopt)) {
					return End::Left;
				}
			} else if (std::ranges::contains(actions, Action::Quit) && leaving.press(onPage) == Quit::Leaves) {
				return End::Left;
			}
		}
		return leaving.open() ? End::Asked : End::Stayed;
	};
	const SDL_Event escape = keyEvent(SDL_SCANCODE_ESCAPE, true), up = keyEvent(SDL_SCANCODE_ESCAPE, false), enter = keyEvent(SDL_SCANCODE_RETURN, true);
	SDL_Event held = escape, heldEnter = enter;
	held.key.repeat = heldEnter.key.repeat = true;
	check(run({escape}) == End::Asked && run({escape, up}) == End::Asked, "quitting: one press asks");
	check(run({enter}) == End::Stayed && run({padEvent(SDL_GAMEPAD_BUTTON_SOUTH)}) == End::Stayed, "quitting: nothing asked");
	check(run({escape, up, escape}) == End::Stayed && run({escape, up, escape, up, escape}) == End::Asked, "quitting: pressed again, it stays");
	check(run({escape, held, held, held}) == End::Asked && run({enter, escape, heldEnter, heldEnter}) == End::Asked, "quitting: held down, nothing answers");
	check(run({escape, enter}) == End::Left && run({escape, keyEvent(SDL_SCANCODE_KP_ENTER, true)}) == End::Left && run({escape, padEvent(SDL_GAMEPAD_BUTTON_SOUTH)}) == End::Left, "quitting: yes");
	check(run({escape, keyEvent(SDL_SCANCODE_BACKSPACE, true)}) == End::Stayed && run({escape, padEvent(SDL_GAMEPAD_BUTTON_EAST)}) == End::Stayed && run({escape, padEvent(SDL_GAMEPAD_BUTTON_NORTH)}) == End::Stayed && run({escape, clickEvent(SDL_BUTTON_RIGHT, true)}) == End::Stayed, "quitting: no");
	check(run({escape, keyEvent(SDL_SCANCODE_SPACE, true), keyEvent(SDL_SCANCODE_F2, true), clickEvent(SDL_BUTTON_LEFT, true), clickEvent(SDL_BUTTON_MIDDLE, true), wheelEvent(-1), padEvent(SDL_GAMEPAD_BUTTON_START), motionEvent(9, 9)}) == End::Asked, "quitting: all else is for nothing");
	check(run({escape, up, escape}, true, true) == End::Stayed && Leaving(false, what).press(true) == Quit::Closes, "quitting: a page is closed instead");
	check(run({escape}, false) == End::Left && Leaving(false, what).press(false) == Quit::Leaves, "quitting: runs that are made up do not ask");
	check(Leaving(true, what).lines().empty(), "quitting: not shown before");

	Leaving asked(true, what);
	check(asked.press(false) == Quit::Asks && asked.lines().size() > what.size(), "quitting: shown");
	const auto lines = asked.lines();
	check(std::ranges::all_of(lines, [](const std::string &line) { return line.size() <= 76 && std::ranges::all_of(line, [](char c) { return apps::signOf(c) != apps::signOf('\x01'); }); }), "quitting: fits");
	// Where the pictures of the letters are, so that a click is on what is seen: the last boxes are of the last line.
	const auto drawn = apps::layOut(lines);
	const auto &corner = drawn.vertices[drawn.vertices.size() - 4].position;
	const std::array last{(corner[0] + 1) / 2 * 480, (corner[1] + 1) / 2 * 272};
	check(apps::lineAt(lines, last[0], last[1]) == lines.size() - 1 && !apps::lineAt(lines, 0, 0) && !apps::lineAt(lines, 479, last[1]) && !apps::lineAt(lines, last[0], 271) && !apps::lineAt(lines, -5, last[1]), "quitting: which line is there");
	const SDL_Event click = clickEvent(SDL_BUTTON_LEFT, true);
	const auto yes = static_cast<float>(std::ranges::find_if(lines, [](const std::string &line) { return line.starts_with("Yes"); }) - lines.begin());
	const std::array onYes{20.f, 12 + 9 * yes};
	check(!asked.handle(click, std::array{20.f, 12.f}) && !asked.handle(click, std::array{300.f, 200.f}) && !asked.handle(clickEvent(SDL_BUTTON_LEFT, false), onYes) && asked.open(), "quitting: clicks beside");
	check(asked.handle(click, onYes) && !asked.open(), "quitting: a click on yes");
	(void)asked.press(false);
	check(!asked.handle(click, last) && !asked.open(), "quitting: a click on no");

	// Before the saved profile is deleted: its name, cut to what fits, and one without.
	const auto deleting = apps::deletingSaved(std::string(90, 'W'));
	check(deleting.size() == 3 && deleting[1] == std::string(40, 'W') && apps::deletingSaved("")[1] == "(without a name)" && apps::deletingSaved("Bravo")[1] == "Bravo", "deleting: the profile's name");
	Leaving deleteAsked(true, deleting);
	check(deleteAsked.press(false) == Quit::Asks && std::ranges::all_of(deleteAsked.lines(), [](const std::string &line) { return line.size() <= 76; }), "deleting: asked, and fits");
	check(!deleteAsked.handle(keyEvent(SDL_SCANCODE_ESCAPE, true), std::nullopt) && !deleteAsked.open(), "deleting: no");

	// In a window of another shape than the PSP's.
	SDL_Window *window = SDL_CreateWindow("test", 960, 744, 0);
	SDL_Event there = click;
	there.button.windowID = SDL_GetWindowID(window);
	there.button.x = 480;
	there.button.y = 372;
	const auto at = apps::clickedAt(there);
	check(at && std::abs((*at)[0] - 240) < 0.01f && std::abs((*at)[1] - 136) < 0.01f && !apps::clickedAt(escape) && !apps::clickedAt(click), "quitting: where a click was");
	SDL_DestroyWindow(window);
}

}  // namespace

int main() {
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		std::fprintf(stderr, "%s\n", SDL_GetError());
		return 1;
	}
	testBinding();
	testFile();
	testTaps();
	testMouse();
	testGamepad();
	testGamepadBefore();
	testPage();
	testList();
	testPages();
	testMenus();
	testLeaving();
	SDL_Quit();
	std::printf(failures == 0 ? "ok\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
