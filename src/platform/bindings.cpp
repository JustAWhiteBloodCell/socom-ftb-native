#include "platform/bindings.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

#include "sim/rules.h"

namespace socom::platform {

namespace {

constexpr Source key(SDL_Scancode code) { return {Source::Kind::Key, code}; }
constexpr Source mouse(int button) { return {Source::Kind::MouseButton, button}; }
constexpr Source button(SDL_GamepadButton code) { return {Source::Kind::Button, code}; }
constexpr Source trigger(SDL_GamepadAxis code) { return {Source::Kind::Trigger, code}; }
constexpr Source stick(SDL_GamepadAxis code) { return {Source::Kind::Stick, code}; }

struct Row {
	Action action;
	Source source;
	std::optional<Scheme> only{};
};
constexpr auto kModern = Scheme::Modern, kLegacy = Scheme::Legacy;

// In the order in which the player is told of them. A gamepad's face buttons are as a PSP's, as the game's pictures show them.
constexpr std::array kRows{
	Row{Action::Move, stick(SDL_GAMEPAD_AXIS_LEFTX)},
	Row{Action::Forward, key(SDL_SCANCODE_W)},
	Row{Action::Forward, key(SDL_SCANCODE_UP), kLegacy},
	Row{Action::Back, key(SDL_SCANCODE_S)},
	Row{Action::Back, key(SDL_SCANCODE_DOWN), kLegacy},
	Row{Action::Left, key(SDL_SCANCODE_A)},
	Row{Action::Left, key(SDL_SCANCODE_LEFT), kLegacy},
	Row{Action::Right, key(SDL_SCANCODE_D)},
	Row{Action::Right, key(SDL_SCANCODE_RIGHT), kLegacy},
	Row{Action::StepLeft, key(SDL_SCANCODE_Q), kLegacy},
	Row{Action::StepRight, key(SDL_SCANCODE_E), kLegacy},
	Row{Action::Look, {Source::Kind::MouseMotion}, kModern},
	Row{Action::Look, stick(SDL_GAMEPAD_AXIS_RIGHTX), kModern},
	Row{Action::Fire, mouse(SDL_BUTTON_LEFT), kModern},
	Row{Action::Fire, key(SDL_SCANCODE_SPACE)},
	Row{Action::Fire, trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), kModern},
	Row{Action::Fire, button(SDL_GAMEPAD_BUTTON_SOUTH)},
	Row{Action::Lock, mouse(SDL_BUTTON_RIGHT), kModern},
	Row{Action::Lock, key(SDL_SCANCODE_LSHIFT)},
	Row{Action::Lock, trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), kModern},
	Row{Action::Lock, button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)},
	Row{Action::Reload, key(SDL_SCANCODE_R)},
	Row{Action::Reload, key(SDL_SCANCODE_E), kModern},
	Row{Action::Reload, button(SDL_GAMEPAD_BUTTON_WEST)},
	Row{Action::Stance, key(SDL_SCANCODE_C)},
	Row{Action::Stance, button(SDL_GAMEPAD_BUTTON_NORTH)},
	Row{Action::LookAround, key(SDL_SCANCODE_F), kLegacy},
	Row{Action::LookAround, button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT), kLegacy},
	Row{Action::Circle, key(SDL_SCANCODE_G)},
	Row{Action::Circle, button(SDL_GAMEPAD_BUTTON_EAST)},
	Row{Action::Mode, key(SDL_SCANCODE_V)},
	Row{Action::Mode, mouse(SDL_BUTTON_MIDDLE), kModern},
	Row{Action::Mode, button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)},
	Row{Action::Aside, key(SDL_SCANCODE_Q), kModern},
	Row{Action::Aside, button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)},
	Row{Action::Map, key(SDL_SCANCODE_TAB)},
	Row{Action::Map, button(SDL_GAMEPAD_BUTTON_BACK)},
	Row{Action::Pause, key(SDL_SCANCODE_P)},
	Row{Action::Pause, button(SDL_GAMEPAD_BUTTON_START)},
	Row{Action::Help, key(SDL_SCANCODE_F2)},
	Row{Action::Help, button(SDL_GAMEPAD_BUTTON_RIGHT_STICK)},
	Row{Action::Hud, key(SDL_SCANCODE_H)},
	Row{Action::Overlay, key(SDL_SCANCODE_F1)},
	Row{Action::Picture, key(SDL_SCANCODE_M)},
	Row{Action::Save, key(SDL_SCANCODE_F5)},
	Row{Action::Load, key(SDL_SCANCODE_F9)},
	Row{Action::Slow, key(SDL_SCANCODE_1)},
	Row{Action::Normal, key(SDL_SCANCODE_2)},
	Row{Action::Fast, key(SDL_SCANCODE_3)},
	Row{Action::Quit, key(SDL_SCANCODE_ESCAPE)},
	Row{Action::Up, key(SDL_SCANCODE_UP)},
	Row{Action::Up, button(SDL_GAMEPAD_BUTTON_DPAD_UP)},
	Row{Action::Down, key(SDL_SCANCODE_DOWN)},
	Row{Action::Down, button(SDL_GAMEPAD_BUTTON_DPAD_DOWN)},
	Row{Action::PageLeft, key(SDL_SCANCODE_LEFT)},
	Row{Action::PageLeft, button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)},
	Row{Action::PageRight, key(SDL_SCANCODE_RIGHT)},
	Row{Action::PageRight, button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)},
	Row{Action::Choose, key(SDL_SCANCODE_RETURN)},
	Row{Action::Choose, key(SDL_SCANCODE_X)},
	Row{Action::Choose, button(SDL_GAMEPAD_BUTTON_SOUTH)},
	Row{Action::Leave, key(SDL_SCANCODE_BACKSPACE)},
	Row{Action::Leave, key(SDL_SCANCODE_Z)},
	Row{Action::Leave, button(SDL_GAMEPAD_BUTTON_EAST)},
	Row{Action::Center, key(SDL_SCANCODE_SPACE)},
	Row{Action::Center, button(SDL_GAMEPAD_BUTTON_WEST)},
	Row{Action::ZoomOut, key(SDL_SCANCODE_Q)},
	Row{Action::ZoomOut, button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)},
	Row{Action::ZoomIn, key(SDL_SCANCODE_E)},
	Row{Action::ZoomIn, button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)},
};

std::vector<Binding> rowsOf(Scheme scheme) {
	std::vector<Binding> out;
	for (const Row &row : kRows) {
		if (!row.only || *row.only == scheme) {
			out.push_back({row.action, row.source});
		}
	}
	return out;
}

constexpr int kPulled = 16384;

bool isHeld(const Held &held, const Source &source) {
	const auto code = static_cast<std::size_t>(source.code);
	switch (source.kind) {
	case Source::Kind::Key: return held.keys[code];
	case Source::Kind::MouseButton: return (held.mouse & SDL_BUTTON_MASK(source.code)) != 0;
	case Source::Kind::Button: return (held.buttons >> code & 1) != 0;
	case Source::Kind::Trigger: return held.axes[code] > kPulled;
	case Source::Kind::MouseMotion:
	case Source::Kind::Stick: break;
	}
	return false;
}

// Of a stick or of two keys, as the PSP reads it.
std::uint8_t byteOf(int axis, bool low, bool high) {
	if (low != high) {
		return low ? 0 : 255;
	}
	return static_cast<std::uint8_t>(std::clamp((axis + 32768) / 256, 0, 255));
}

// The stick that looks: slow near its middle, so that one can aim.
constexpr float kDead = 0.15f, kAcross = 200 * 100, kUpward = 130 * 100;  // the last two in hundredths of a degree a second
float lookRate(std::int16_t axis, float most) {
	const float value = std::clamp(static_cast<float>(axis) / 32767, -1.f, 1.f);
	const float past = std::max((std::abs(value) - kDead) / (1 - kDead), 0.f);
	return std::copysign(past * past * most, value);
}

std::int16_t take(float &value) {
	const float whole = std::clamp(std::trunc(value), -32767.f, 32767.f);
	value -= whole;
	return static_cast<std::int16_t>(whole);
}

constexpr std::size_t kName = 17, kColumn = 37;

std::string keyOfHelp(Scheme scheme, Device device) {
	for (const Binding &binding : bindings(scheme)) {
		if (binding.action == Action::Help && binding.source.device() == device) {
			return nameOf(binding.source);
		}
	}
	return {};
}

}  // namespace

std::span<const Binding> bindings(Scheme scheme) {
	static const std::vector<Binding> modern = rowsOf(Scheme::Modern), legacy = rowsOf(Scheme::Legacy);
	return scheme == Scheme::Modern ? modern : legacy;
}

std::string_view nameOf(Action action, Scheme scheme) {
	const bool modern = scheme == Scheme::Modern;
	switch (action) {
	case Action::Move: return modern ? "Move" : "Move and turn";
	case Action::Forward: return "Forward";
	case Action::Back: return "Back";
	case Action::Left: return modern ? "Left" : "Turn left";
	case Action::Right: return modern ? "Right" : "Turn right";
	case Action::StepLeft: return "Step left";
	case Action::StepRight: return "Step right";
	case Action::Look: return "Look";
	case Action::Fire: return "Fire, throw";
	case Action::Lock: return "Target lock";
	case Action::Reload: return "Act, hold: load";
	case Action::Stance: return "Stance";
	case Action::LookAround: return "Look around";
	case Action::Circle: return "Orders, photo";
	case Action::Mode: return "Mode, hold: wheel";
	case Action::Aside: return modern ? "Wheel: rifle" : "Step aside";
	case Action::Map: return "Map";
	case Action::Pause: return "Pause";
	case Action::Help: return "These controls";
	case Action::Hud: return "HUD on, off";
	case Action::Overlay: return "Details on, off";
	case Action::Picture: return "Accurate look";
	case Action::Save: return "Save";
	case Action::Load: return "Load";
	case Action::Slow: return "Half speed";
	case Action::Normal: return "Normal speed";
	case Action::Fast: return "Double speed";
	case Action::Quit: return "Quit";
	case Action::Up: return "Pages: up";
	case Action::Down: return "Pages: down";
	case Action::PageLeft: return "Pages: left";
	case Action::PageRight: return "Pages: right";
	case Action::Choose: return "Pages: choose";
	case Action::Leave: return "Pages: back";
	case Action::Center: return "Map: to player";
	case Action::ZoomOut: return "Map: zoom out";
	case Action::ZoomIn: return "Map: zoom in";
	}
	return {};
}

std::string nameOf(const Source &source) {
	switch (source.kind) {
	case Source::Kind::Key: {
		// As the keyboard has it: what is W on one is Z on another.
		const std::string name = SDL_GetKeyName(SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(source.code), SDL_KMOD_NONE, false));
		return name.empty() ? SDL_GetScancodeName(static_cast<SDL_Scancode>(source.code)) : name;
	}
	case Source::Kind::MouseButton: return source.code == SDL_BUTTON_LEFT ? "Left mouse" : source.code == SDL_BUTTON_RIGHT ? "Right mouse" : "Middle mouse";
	case Source::Kind::MouseMotion: return "Mouse";
	case Source::Kind::Trigger: return source.code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "L trigger" : "R trigger";
	case Source::Kind::Stick: return source.code == SDL_GAMEPAD_AXIS_LEFTX ? "Left stick" : "Right stick";
	case Source::Kind::Button: break;
	}
	switch (source.code) {
	case SDL_GAMEPAD_BUTTON_SOUTH: return "A / cross";
	case SDL_GAMEPAD_BUTTON_EAST: return "B / circle";
	case SDL_GAMEPAD_BUTTON_WEST: return "X / square";
	case SDL_GAMEPAD_BUTTON_NORTH: return "Y / triangle";
	case SDL_GAMEPAD_BUTTON_BACK: return "Back";
	case SDL_GAMEPAD_BUTTON_START: return "Start";
	case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "Press R stick";
	case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "L button";
	case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "R button";
	case SDL_GAMEPAD_BUTTON_DPAD_UP: return "Pad up";
	case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "Pad down";
	case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "Pad left";
	case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "Pad right";
	default: return std::format("Button {}", source.code);
	}
}

std::vector<Action> actionsOf(Scheme scheme, const SDL_Event &event) {
	Source source{};
	if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
		source = key(event.key.scancode);
	} else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
		source = mouse(event.button.button);
	} else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
		source = button(static_cast<SDL_GamepadButton>(event.gbutton.button));
	} else {
		return {};
	}
	std::vector<Action> out;
	for (const Binding &binding : bindings(scheme)) {
		if (binding.source == source) {
			out.push_back(binding.action);
		}
	}
	return out;
}

bool isHeld(Scheme scheme, const Held &held, Action action) {
	return std::ranges::any_of(bindings(scheme), [&](const Binding &binding) { return binding.action == action && isHeld(held, binding.source); });
}

void Look::mouse(float right, float down) {
	constexpr float kEach = 8;
	x += right * kEach;
	y -= down * kEach;
}

sim::Input inputOf(Scheme scheme, const Held &held, Look &look) {
	const auto on = [&](Action action) { return isHeld(scheme, held, action); };
	sim::Input input;
	input.mode = on(Action::Mode);
	// With the wheel they choose, and do not go anywhere.
	const bool stepLeft = on(Action::StepLeft), stepRight = on(Action::StepRight);
	const bool left = stepLeft && !input.mode, right = stepRight && !input.mode;
	input.strafe = left || right || (input.mode && stepLeft) || on(Action::Aside);
	input.stickX = byteOf(held.axes[SDL_GAMEPAD_AXIS_LEFTX], left || on(Action::Left), right || on(Action::Right));
	input.stickY = byteOf(held.axes[SDL_GAMEPAD_AXIS_LEFTY], on(Action::Forward), on(Action::Back));
	input.lock = on(Action::Lock);
	input.stance = on(Action::Stance);
	input.freeLook = on(Action::LookAround);
	input.fire = on(Action::Fire);
	input.reload = on(Action::Reload);
	input.circle = on(Action::Circle);
	if (scheme == Scheme::Modern) {
		input.twoSticks = true;
		look.x += lookRate(held.axes[SDL_GAMEPAD_AXIS_RIGHTX], kAcross * sim::rules::kStep);
		look.y -= lookRate(held.axes[SDL_GAMEPAD_AXIS_RIGHTY], kUpward * sim::rules::kStep);
		input.lookX = take(look.x);
		input.lookY = take(look.y);
	} else {
		look = {};
	}
	return input;
}

std::vector<std::string> help(Scheme scheme, Device device) {
	std::vector<std::pair<Action, std::string>> found;
	for (const Binding &binding : bindings(scheme)) {
		if (binding.source.device() != device) {
			continue;
		}
		const auto before = std::ranges::find(found, binding.action, &std::pair<Action, std::string>::first);
		if (before == found.end()) {
			found.emplace_back(binding.action, nameOf(binding.source));
		} else if (// Others that do the same are told of as far as there is room.
				   before->second.size() + nameOf(binding.source).size() + 3 + kName + 1 < kColumn) {
			before->second += ", " + nameOf(binding.source);
		}
	}
	std::vector<std::string> lines{std::format("Controls: {}, {}", scheme == Scheme::Modern ? "modern" : "legacy, as on a PSP", device == Device::Keyboard ? "keyboard and mouse" : "gamepad"), ""};
	const std::size_t rows = (found.size() + 1) / 2;
	for (std::size_t i = 0; i < rows; ++i) {
		const auto cell = [&](std::size_t at) { return at < found.size() ? std::format("{:<{}} {}", nameOf(found[at].first, scheme), kName, found[at].second) : std::string(); };
		lines.push_back(std::format("{:<{}} {}", cell(i), kColumn, cell(i + rows)));
	}
	lines.emplace_back();
	lines.emplace_back("In the wheel: fire, orders, lock, act and stance choose from it.");
	lines.push_back(keyOfHelp(scheme, device) + " closes this");
	return lines;
}

std::string hint(Scheme scheme, Device device) {
	return keyOfHelp(scheme, device) + ": controls";
}

}  // namespace socom::platform
