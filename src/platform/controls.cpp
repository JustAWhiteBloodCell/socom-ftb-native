#include "platform/controls.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "sim/rules.h"

namespace socom::platform {

namespace {

constexpr std::int16_t kAll = 32767;

void put(Held &held, const Source &source, bool on) {
	const auto code = static_cast<std::size_t>(source.code);
	switch (source.kind) {
	case Source::Kind::Key:
		if (code < held.keys.size()) {
			held.keys[code] = on;
		}
		break;
	case Source::Kind::MouseButton: held.mouse = on ? held.mouse | SDL_BUTTON_MASK(source.code) : held.mouse & ~SDL_BUTTON_MASK(source.code); break;
	case Source::Kind::Wheel: held.wheel = on ? held.wheel | 1u << code : held.wheel & ~(1u << code); break;
	case Source::Kind::Button: held.buttons = on ? held.buttons | std::uint64_t{1} << code : held.buttons & ~(std::uint64_t{1} << code); break;
	case Source::Kind::Trigger: held.axes[code] = on ? kAll : std::int16_t{0}; break;
	case Source::Kind::MouseMotion:
	case Source::Kind::Stick: break;
	}
}

}  // namespace

std::optional<Controls> Controls::create(Layout layout) {
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
		return std::nullopt;
	}
	Controls out(std::move(layout));
	// A gamepad that was there before is told of once, to whoever read the events then: the menus, before a mission's controls are made.
	int pads = 0;
	if (SDL_JoystickID *ids = SDL_GetGamepads(&pads); ids != nullptr) {
		if (pads > 0) {
			out.gamepad_ = SDL_OpenGamepad(ids[0]);
		}
		SDL_free(ids);
	}
	// For finding out what a device sends, where nobody here has one: a Steam Deck's stick, for one.
	const char *logging = std::getenv("SOCOM_LOG_INPUT");
	out.log_ = logging != nullptr && std::string_view(logging) != "" && std::string_view(logging) != "0";
	if (out.log_) {
		int count = 0;
		SDL_JoystickID *all = SDL_GetJoysticks(&count);
		std::fprintf(stderr, "input: %d joysticks at the start, gamepad %u is ours\n", count, out.gamepad_ != nullptr ? static_cast<unsigned>(SDL_GetGamepadID(out.gamepad_)) : 0u);
		for (int i = 0; all != nullptr && i < count; ++i) {
			const SDL_JoystickID id = all[i];
			const char *name = SDL_GetJoystickNameForID(id);
			std::fprintf(stderr, "input: joystick %u \"%s\" vendor %04x product %04x, %s\n", static_cast<unsigned>(id), name != nullptr ? name : "", SDL_GetJoystickVendorForID(id), SDL_GetJoystickProductForID(id),
						 SDL_IsGamepad(id) ? "a gamepad" : "not a gamepad");
		}
		SDL_free(all);
	}
	return out;
}

void Controls::tell(const SDL_Event &event) const {
	const auto ours = [&](SDL_JoystickID which) { return gamepad_ != nullptr && SDL_GetGamepadID(gamepad_) == which ? "ours" : "not ours"; };
	switch (event.type) {
	case SDL_EVENT_JOYSTICK_ADDED:
	case SDL_EVENT_JOYSTICK_REMOVED: {
		const char *name = SDL_GetJoystickNameForID(event.jdevice.which);
		std::fprintf(stderr, "input: joystick %u %s \"%s\", %s\n", static_cast<unsigned>(event.jdevice.which), event.type == SDL_EVENT_JOYSTICK_ADDED ? "added" : "removed", name != nullptr ? name : "",
					 SDL_IsGamepad(event.jdevice.which) ? "a gamepad" : "not a gamepad");
		break;
	}
	case SDL_EVENT_GAMEPAD_ADDED:
	case SDL_EVENT_GAMEPAD_REMOVED: {
		const char *name = SDL_GetGamepadNameForID(event.gdevice.which);
		std::fprintf(stderr, "input: gamepad %u %s \"%s\", %s\n", static_cast<unsigned>(event.gdevice.which), event.type == SDL_EVENT_GAMEPAD_ADDED ? "added" : "removed", name != nullptr ? name : "", ours(event.gdevice.which));
		break;
	}
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_UP: {
		const char *name = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(event.gbutton.button));
		std::fprintf(stderr, "input: gamepad %u button %s %s, %s\n", static_cast<unsigned>(event.gbutton.which), name != nullptr ? name : "?", event.gbutton.down ? "down" : "up", ours(event.gbutton.which));
		break;
	}
	case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
		const char *name = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(event.gaxis.axis));
		std::fprintf(stderr, "input: gamepad %u axis %s %d, %s\n", static_cast<unsigned>(event.gaxis.which), name != nullptr ? name : "?", event.gaxis.value, ours(event.gaxis.which));
		break;
	}
	case SDL_EVENT_JOYSTICK_AXIS_MOTION:
		std::fprintf(stderr, "input: joystick %u axis %d %d\n", static_cast<unsigned>(event.jaxis.which), event.jaxis.axis, event.jaxis.value);
		break;
	case SDL_EVENT_JOYSTICK_HAT_MOTION:
		std::fprintf(stderr, "input: joystick %u hat %d %d\n", static_cast<unsigned>(event.jhat.which), event.jhat.hat, event.jhat.value);
		break;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
		if (!event.key.repeat) {
			std::fprintf(stderr, "input: key %s %s\n", SDL_GetScancodeName(event.key.scancode), event.key.down ? "down" : "up");
		}
		break;
	case SDL_EVENT_MOUSE_MOTION: std::fprintf(stderr, "input: mouse moves %.1f %.1f\n", static_cast<double>(event.motion.xrel), static_cast<double>(event.motion.yrel)); break;
	case SDL_EVENT_MOUSE_WHEEL: std::fprintf(stderr, "input: wheel %.1f %.1f\n", static_cast<double>(event.wheel.x), static_cast<double>(event.wheel.y)); break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP: std::fprintf(stderr, "input: mouse button %d %s\n", event.button.button, event.button.down ? "down" : "up"); break;
	default: break;
	}
}

Controls::~Controls() {
	if (gamepad_ != nullptr) {
		SDL_CloseGamepad(gamepad_);
	}
}

std::vector<Action> Controls::handle(const SDL_Event &event) {
	if (log_) {
		tell(event);
	}
	const auto mine = [&](SDL_JoystickID which) { return gamepad_ != nullptr && SDL_GetGamepadID(gamepad_) == which; };
	auto source = sourceOf(event);
	switch (event.type) {
	case SDL_EVENT_GAMEPAD_ADDED:
		if (gamepad_ == nullptr) {
			gamepad_ = SDL_OpenGamepad(event.gdevice.which);
		}
		break;
	case SDL_EVENT_GAMEPAD_REMOVED:
		if (mine(event.gdevice.which)) {
			SDL_CloseGamepad(gamepad_);
			gamepad_ = nullptr;
			device_ = Device::Keyboard;
			now_.buttons = tapped_.buttons = 0;
			now_.axes = tapped_.axes = {};
		}
		break;
	case SDL_EVENT_MOUSE_MOTION:
		if (captured_ != nullptr && aims_) {
			look_.mouse(event.motion.xrel, event.motion.yrel, static_cast<float>(layout_.speeds.mouse) / 10 * slower_);
		}
		break;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_MOUSE_WHEEL:
	case SDL_EVENT_MOUSE_BUTTON_DOWN: device_ = Device::Keyboard; break;
	case SDL_EVENT_KEY_UP: put(now_, {Source::Kind::Key, event.key.scancode}, false); break;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		put(now_, {Source::Kind::MouseButton, event.button.button}, false);
		put(past_, {Source::Kind::MouseButton, event.button.button}, false);
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		// Only the first gamepad steers.
		if (!mine(event.gbutton.which)) {
			return {};
		}
		if (source) {
			device_ = Device::Gamepad;
		} else {
			put(now_, {Source::Kind::Button, event.gbutton.button}, false);
			put(past_, {Source::Kind::Button, event.gbutton.button}, false);
		}
		break;
	case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
		if (!mine(event.gaxis.which) || event.gaxis.axis >= now_.axes.size()) {
			return {};
		}
		std::int16_t &axis = now_.axes[event.gaxis.axis];
		// Pulled further, it does not begin again.
		if (source && isHeld(now_, *source)) {
			source.reset();
		}
		axis = event.gaxis.value;
		if (axis > kAll / 2 || axis < -kAll / 2) {
			device_ = Device::Gamepad;
		}
		break;
	}
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		now_.keys = {};
		now_.mouse = 0;
		tapped_ = {};
		break;
	default: break;
	}
	if (!source) {
		return {};
	}
	// What the mouse does before it is the window's, or on a page, is not for the player.
	const bool ofMouse = source->kind == Source::Kind::MouseButton || source->kind == Source::Kind::Wheel;
	if (!ofMouse || captured_ != nullptr) {
		// A trigger has its axis, and a wheel does not stay turned.
		if (source->kind != Source::Kind::Trigger && source->kind != Source::Kind::Wheel) {
			put(now_, *source, true);
		}
		put(tapped_, *source, true);
	}
	std::vector<Action> out;
	for (const Binding &row : layout_.rows()) {
		if (row.source == *source) {
			out.push_back(row.action);
		}
	}
	return out;
}

sim::Input Controls::read() {
	Held all = now_;
	for (std::size_t i = 0; i < all.keys.size(); ++i) {
		all.keys[i] = all.keys[i] || tapped_.keys[i];
	}
	all.wheel = tapped_.wheel;
	past_.mouse &= now_.mouse;
	past_.buttons &= now_.buttons;
	all.mouse = (all.mouse & ~past_.mouse) | tapped_.mouse;
	all.buttons = (all.buttons & ~past_.buttons) | tapped_.buttons;
	for (const std::size_t axis : {std::size_t{SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, std::size_t{SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}}) {
		all.axes[axis] = std::max(all.axes[axis], tapped_.axes[axis]);
	}
	tapped_ = {};
	return inputOf(layout_, all, look_, slower_);
}

void Controls::steady(const sim::Player &player) {
	using sim::rules::kZooms;
	const auto &here = kZooms[std::min<std::size_t>(player.zoom, kZooms.size() - 1)];
	slower_ = player.binoculars ? static_cast<float>(layout_.speeds.binoculars) / 10 * kZooms[0][1] / here[1] : sim::zoomed(player) ? 1 / player.nearer : 1;
}

void Controls::forget() {
	tapped_ = {};
	past_.mouse = now_.mouse;
	past_.buttons = now_.buttons;
	look_ = {};
}

void Controls::capture(bool on) {
	SDL_Window *wanted = on && layout_.scheme() == Scheme::Modern ? SDL_GetKeyboardFocus() : nullptr;
	if (wanted == captured_) {
		return;
	}
	if (captured_ != nullptr) {
		SDL_SetWindowRelativeMouseMode(captured_, false);
	}
	// Where the mouse cannot be held, its motion counts as far as the window goes.
	if (wanted != nullptr) {
		SDL_SetWindowRelativeMouseMode(wanted, true);
	}
	captured_ = wanted;
	// A button that is down from before, as from a click on a page, is not for the player.
	now_.mouse = tapped_.mouse = tapped_.wheel = 0;
	look_ = {};
}

}  // namespace socom::platform
