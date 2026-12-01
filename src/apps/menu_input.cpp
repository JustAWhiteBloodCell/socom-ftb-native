#include "menu_input.h"

#include <array>
#include <format>
#include <string_view>

#include "ui/player.h"

namespace socom::apps {

namespace {

using platform::Device;

struct Row {
	std::uint32_t button;
	std::string_view name;
	std::array<SDL_Keycode, 2> keys;
	SDL_GamepadButton pad;
	std::string_view mouse{};
};
constexpr std::array kRows{
	Row{ui::kUp, "Up", {SDLK_UP}, SDL_GAMEPAD_BUTTON_DPAD_UP, "wheel"},
	Row{ui::kDown, "Down", {SDLK_DOWN}, SDL_GAMEPAD_BUTTON_DPAD_DOWN, "wheel"},
	Row{ui::kLeft, "Left", {SDLK_LEFT}, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
	Row{ui::kRight, "Right", {SDLK_RIGHT}, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
	Row{ui::kCross, "Cross: choose", {SDLK_RETURN, SDLK_X}, SDL_GAMEPAD_BUTTON_SOUTH, "left click"},
	Row{ui::kCircle, "Circle: back", {SDLK_BACKSPACE, SDLK_Z}, SDL_GAMEPAD_BUTTON_EAST, "right click"},
	Row{ui::kSquare, "Square", {SDLK_A}, SDL_GAMEPAD_BUTTON_WEST},
	Row{ui::kTriangle, "Triangle", {SDLK_S}, SDL_GAMEPAD_BUTTON_NORTH},
	Row{ui::kLeftShoulder, "L", {SDLK_Q}, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
	Row{ui::kRightShoulder, "R", {SDLK_W}, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
	Row{ui::kStart, "Start", {SDLK_SPACE}, SDL_GAMEPAD_BUTTON_START},
	Row{ui::kSelect, "Select", {SDLK_TAB}, SDL_GAMEPAD_BUTTON_BACK},
};

struct Command {
	MenuCommand command;
	std::string_view name;
	SDL_Keycode key;
	SDL_GamepadButton pad = SDL_GAMEPAD_BUTTON_INVALID;
};
constexpr std::array kCommands{
	Command{MenuCommand::Help, "These controls", SDLK_F2, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
	Command{MenuCommand::Look, "Accurate look", SDLK_M},
	Command{MenuCommand::Restart, "Start over", SDLK_R},
	Command{MenuCommand::Quit, "Quit", SDLK_ESCAPE},
};

std::string nameOf(SDL_GamepadButton button) { return platform::nameOf({platform::Source::Kind::Button, button}); }

}  // namespace

std::uint32_t menuButtons(const SDL_Event &event) {
	switch (event.type) {
	case SDL_EVENT_KEY_DOWN:
		for (const Row &row : kRows) {
			if (!event.key.repeat && (event.key.key == row.keys[0] || (row.keys[1] != 0 && event.key.key == row.keys[1]))) {
				return row.button;
			}
		}
		return 0;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		for (const Row &row : kRows) {
			if (event.gbutton.button == row.pad) {
				return row.button;
			}
		}
		return 0;
	case SDL_EVENT_MOUSE_BUTTON_DOWN: return event.button.button == SDL_BUTTON_LEFT ? ui::kCross : event.button.button == SDL_BUTTON_RIGHT ? ui::kCircle : 0u;
	case SDL_EVENT_MOUSE_WHEEL: return event.wheel.y > 0 ? ui::kUp : event.wheel.y < 0 ? ui::kDown : 0u;
	default: return 0;
	}
}

std::uint32_t menuReleased(const SDL_Event &event) {
	for (const Row &row : kRows) {
		if ((event.type == SDL_EVENT_KEY_UP && (event.key.key == row.keys[0] || (row.keys[1] != 0 && event.key.key == row.keys[1]))) ||
			(event.type == SDL_EVENT_GAMEPAD_BUTTON_UP && event.gbutton.button == row.pad)) {
			return row.button;
		}
	}
	return 0;
}

MenuCommand menuCommand(const SDL_Event &event) {
	for (const Command &one : kCommands) {
		if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key == one.key) ||
			(event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && one.pad != SDL_GAMEPAD_BUTTON_INVALID && event.gbutton.button == one.pad)) {
			return one.command;
		}
	}
	return MenuCommand::None;
}

std::vector<std::string> menuHelp(Device device) {
	std::vector<std::string> out{std::format("Controls of the menus, {}", device == Device::Keyboard ? "keyboard and mouse" : "gamepad"), ""};
	const auto tell = [&](std::string_view name, const std::string &what) { out.push_back(std::format("{:<17} {}", name, what)); };
	for (const Row &row : kRows) {
		std::string what = nameOf(row.pad);
		if (device == Device::Keyboard) {
			what = SDL_GetKeyName(row.keys[0]);
			if (row.keys[1] != 0) {
				what += std::string(", ") + SDL_GetKeyName(row.keys[1]);
			}
			if (!row.mouse.empty()) {
				what += ", " + std::string(row.mouse);
			}
		}
		tell(row.name, what);
	}
	out.emplace_back();
	std::string closes;
	for (const Command &one : kCommands) {
		if (device == Device::Keyboard || one.pad != SDL_GAMEPAD_BUTTON_INVALID) {
			tell(one.name, device == Device::Keyboard ? SDL_GetKeyName(one.key) : nameOf(one.pad));
			if (one.command == MenuCommand::Help) {
				closes = device == Device::Keyboard ? SDL_GetKeyName(one.key) : nameOf(one.pad);
			}
		}
	}
	out.emplace_back();
	out.push_back("In a mission " + closes + " shows its own, and changes them.");
	out.push_back(closes + (device == Device::Keyboard ? " or Escape closes this" : " closes this"));
	return out;
}

}  // namespace socom::apps
