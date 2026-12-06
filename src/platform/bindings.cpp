#include "platform/bindings.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <optional>

#include "sim/rules.h"

namespace socom::platform {

namespace {

constexpr Source key(SDL_Scancode code) { return {Source::Kind::Key, code}; }
constexpr Source mouse(int button) { return {Source::Kind::MouseButton, button}; }
constexpr Source wheel(int way) { return {Source::Kind::Wheel, way}; }
constexpr Source button(SDL_GamepadButton code) { return {Source::Kind::Button, code}; }
constexpr Source trigger(SDL_GamepadAxis code) { return {Source::Kind::Trigger, code}; }
constexpr Source stick(SDL_GamepadAxis code) { return {Source::Kind::Stick, code}; }

struct Row {
	Action action;
	Source source;
	std::optional<Scheme> only{};
};
constexpr auto kModern = Scheme::Modern, kLegacy = Scheme::Legacy;

// The arrows move in both schemes: a Steam Deck outside Steam's game layouts sends its left stick as them (README, the Steam Deck).
// In the order in which the player is told of them. A gamepad's face buttons are as a PSP's, as the game's pictures show them.
constexpr std::array kRows{
	Row{Action::Move, stick(SDL_GAMEPAD_AXIS_LEFTX)},
	Row{Action::Forward, key(SDL_SCANCODE_W)},
	Row{Action::Forward, key(SDL_SCANCODE_UP)},
	Row{Action::Back, key(SDL_SCANCODE_S)},
	Row{Action::Back, key(SDL_SCANCODE_DOWN)},
	Row{Action::Left, key(SDL_SCANCODE_A)},
	Row{Action::Left, key(SDL_SCANCODE_LEFT)},
	Row{Action::Right, key(SDL_SCANCODE_D)},
	Row{Action::Right, key(SDL_SCANCODE_RIGHT)},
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
	Row{Action::Nearer, wheel(1), kModern},
	Row{Action::Nearer, key(SDL_SCANCODE_PAGEUP)},
	Row{Action::Nearer, button(SDL_GAMEPAD_BUTTON_DPAD_UP)},
	Row{Action::Farther, wheel(2), kModern},
	Row{Action::Farther, key(SDL_SCANCODE_PAGEDOWN)},
	Row{Action::Farther, button(SDL_GAMEPAD_BUTTON_DPAD_DOWN)},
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

constexpr std::array kMenuRows{
	Binding{Action::Help, key(SDL_SCANCODE_F2)},
	Binding{Action::Help, button(SDL_GAMEPAD_BUTTON_RIGHT_STICK)},
	Binding{Action::Picture, key(SDL_SCANCODE_M)},
	Binding{Action::Quit, key(SDL_SCANCODE_ESCAPE)},
	Binding{Action::MenuUp, key(SDL_SCANCODE_UP)},
	Binding{Action::MenuUp, wheel(1)},
	Binding{Action::MenuUp, button(SDL_GAMEPAD_BUTTON_DPAD_UP)},
	Binding{Action::MenuDown, key(SDL_SCANCODE_DOWN)},
	Binding{Action::MenuDown, wheel(2)},
	Binding{Action::MenuDown, button(SDL_GAMEPAD_BUTTON_DPAD_DOWN)},
	Binding{Action::MenuLeft, key(SDL_SCANCODE_LEFT)},
	Binding{Action::MenuLeft, button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)},
	Binding{Action::MenuRight, key(SDL_SCANCODE_RIGHT)},
	Binding{Action::MenuRight, button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)},
	Binding{Action::MenuCross, key(SDL_SCANCODE_RETURN)},
	Binding{Action::MenuCross, key(SDL_SCANCODE_X)},
	Binding{Action::MenuCross, mouse(SDL_BUTTON_LEFT)},
	Binding{Action::MenuCross, button(SDL_GAMEPAD_BUTTON_SOUTH)},
	Binding{Action::MenuCircle, key(SDL_SCANCODE_BACKSPACE)},
	Binding{Action::MenuCircle, key(SDL_SCANCODE_Z)},
	Binding{Action::MenuCircle, mouse(SDL_BUTTON_RIGHT)},
	Binding{Action::MenuCircle, button(SDL_GAMEPAD_BUTTON_EAST)},
	Binding{Action::MenuSquare, key(SDL_SCANCODE_A)},
	Binding{Action::MenuSquare, button(SDL_GAMEPAD_BUTTON_WEST)},
	Binding{Action::MenuTriangle, key(SDL_SCANCODE_S)},
	Binding{Action::MenuTriangle, button(SDL_GAMEPAD_BUTTON_NORTH)},
	Binding{Action::MenuL, key(SDL_SCANCODE_Q)},
	Binding{Action::MenuL, button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)},
	Binding{Action::MenuR, key(SDL_SCANCODE_W)},
	Binding{Action::MenuR, button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)},
	Binding{Action::MenuStart, key(SDL_SCANCODE_SPACE)},
	Binding{Action::MenuStart, button(SDL_GAMEPAD_BUTTON_START)},
	Binding{Action::MenuSelect, key(SDL_SCANCODE_TAB)},
	Binding{Action::MenuSelect, button(SDL_GAMEPAD_BUTTON_BACK)},
	Binding{Action::MenuRestart, key(SDL_SCANCODE_R)},
};

std::vector<Binding> rowsOf(Scheme scheme) {
	if (scheme == Scheme::Menus) {
		return {kMenuRows.begin(), kMenuRows.end()};
	}
	std::vector<Binding> out;
	for (const Row &row : kRows) {
		if (!row.only || *row.only == scheme) {
			out.push_back({row.action, row.source});
		}
	}
	return out;
}

// For files, so these stay as they are. In the order of Action.
constexpr std::array<std::string_view, 52> kFileNames{
	"move", "forward", "back", "left", "right", "step-left", "step-right", "look", "fire", "lock", "reload", "stance", "look-around", "circle", "mode", "aside", "nearer", "farther",
	"map", "pause", "help", "hud", "overlay", "picture", "save", "load", "slow", "normal", "fast", "quit",
	"up", "down", "page-left", "page-right", "choose", "leave", "center", "zoom-out", "zoom-in",
	"menu-up", "menu-down", "menu-left", "menu-right", "menu-cross", "menu-circle", "menu-square", "menu-triangle", "menu-l", "menu-r", "menu-start", "menu-select", "menu-restart"};
static_assert(kFileNames.size() == static_cast<std::size_t>(Action::MenuRestart) + 1);

// When an action is asked for: while playing, on pages (of the HUD or menus, which never meet in a scheme), or in both.
enum class Used { Playing, Pages, Both };
Used usedIn(Action action) { return action < Action::Map ? Used::Playing : action < Action::Up ? Used::Both : Used::Pages; }
bool together(Action a, Action b) { return usedIn(a) == usedIn(b) || usedIn(a) == Used::Both || usedIn(b) == Used::Both; }

// What a mouse has stays when a key is given, and the other way round.
int kindOf(const Source &source) { return source.kind == Source::Kind::Key ? 0 : source.kind == Source::Kind::MouseButton || source.kind == Source::Kind::Wheel ? 1 : 2; }

// A name for each kind that can be chosen, and how many there are of it.
struct Named {
	Source::Kind kind;
	std::string_view name;
	int first, end;
};
constexpr std::array kKinds{Named{Source::Kind::Key, "key", SDL_SCANCODE_A, SDL_SCANCODE_COUNT}, Named{Source::Kind::MouseButton, "mouse", 1, 9}, Named{Source::Kind::Wheel, "wheel", 1, 3},
							Named{Source::Kind::Button, "button", 0, SDL_GAMEPAD_BUTTON_COUNT}, Named{Source::Kind::Trigger, "trigger", SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER + 1}};

std::optional<int> numberIn(std::string_view text) {
	int out = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
	return error == std::errc() && end == text.data() + text.size() ? std::optional(out) : std::nullopt;
}

std::optional<Source> sourceIn(std::string_view text) {
	for (const Named &one : kKinds) {
		const auto code = text.starts_with(one.name) ? numberIn(text.substr(one.name.size())) : std::nullopt;
		if (code && *code >= one.first && *code < one.end) {
			return Source{one.kind, *code};
		}
	}
	return std::nullopt;
}

std::string_view prefixOf(Scheme scheme) { return scheme == Scheme::Modern ? "modern." : scheme == Scheme::Legacy ? "legacy." : "menus."; }

constexpr std::size_t kLargestFile = 64 * 1024;

std::string textOf(const std::filesystem::path &file) {
	std::ifstream in(file, std::ios::binary);
	std::string text(kLargestFile, '\0');
	in.read(text.data(), static_cast<std::streamsize>(text.size()));
	text.resize(static_cast<std::size_t>(in.gcount()));
	return text;
}

// What is before the next separator, which goes with it.
std::string_view next(std::string_view &text, char separator) {
	const std::string_view out = text.substr(0, text.find(separator));
	text.remove_prefix(std::min(out.size() + 1, text.size()));
	return out;
}

constexpr int kPulled = 16384;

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

}  // namespace

Layout::Layout(Scheme scheme) : scheme_(scheme), rows_(rowsOf(scheme)) {}

std::vector<Action> Layout::actions() const {
	std::vector<Action> out;
	for (const Binding &row : rowsOf(scheme_)) {
		if (std::ranges::find(out, row.action) == out.end()) {
			out.push_back(row.action);
		}
	}
	return out;
}

bool Layout::changeable(Action action) { return action != Action::Move && action != Action::Look && action != Action::Help && action != Action::Quit; }

void Layout::take(Action action, Source source) {
	std::erase_if(rows_, [&](const Binding &row) { return row.source == source && changeable(row.action) && together(row.action, action); });
	// Rows are in the order of actions.
	rows_.insert(std::ranges::upper_bound(rows_, action, {}, &Binding::action), {action, source});
}

bool Layout::bind(Action action, Source source) {
	if (!changeable(action) || std::ranges::any_of(rows_, [&](const Binding &row) { return row.source == source && !changeable(row.action); })) {
		return false;
	}
	std::erase_if(rows_, [&](const Binding &row) { return row.action == action && kindOf(row.source) == kindOf(source); });
	take(action, source);
	return true;
}

void Layout::clear(Action action, Device device) {
	if (changeable(action)) {
		std::erase_if(rows_, [&](const Binding &row) { return row.action == action && row.source.device() == device; });
	}
}

void Layout::reset(Action action, Device device) {
	if (!changeable(action)) {
		return;
	}
	clear(action, device);
	for (const Binding &row : rowsOf(scheme_)) {
		if (row.action == action && row.source.device() == device) {
			take(action, row.source);
		}
	}
}

// In the order of sim::Assist, in a file.
constexpr std::array<std::string_view, 3> kAssistNames{"off", "light", "game"};

std::string_view nameOf(sim::Assist assist) {
	switch (assist) {
	case sim::Assist::Off: return "Off";
	case sim::Assist::Light: return "Light";
	case sim::Assist::Game: return "As in the game";
	}
	return {};
}

std::string Layout::write() const {
	std::string out;
	const std::string_view prefix = prefixOf(scheme_);
	if (scheme_ != Scheme::Menus) {
		out += std::format("{}mouse-speed={}\n{}stick-speed={}\n{}binoculars-speed={}\n", prefix, speeds.mouse, prefix, speeds.stick, prefix, speeds.binoculars);
		out += std::format("{}aim-assist={}\n", prefix, kAssistNames[static_cast<std::size_t>(assist)]);
	}
	for (const Action action : actions()) {
		if (!changeable(action)) {
			continue;
		}
		out += std::format("{}{}=", prefix, kFileNames[static_cast<std::size_t>(action)]);
		bool first = true;
		for (const Binding &row : rows_) {
			const auto kind = std::ranges::find(kKinds, row.source.kind, &Named::kind);
			if (row.action == action && kind != kKinds.end()) {
				out += std::format("{}{}{}", first ? "" : " ", kind->name, row.source.code);
				first = false;
			}
		}
		out += '\n';
	}
	return out;
}

void Layout::read(std::string_view text) {
	constexpr std::size_t kMostSources = 8;
	std::vector<std::pair<Action, std::string_view>> found;
	const std::vector<Action> mine = actions();
	while (!text.empty()) {
		std::string_view value = next(text, '\n');
		if (value.ends_with('\r')) {
			value.remove_suffix(1);
		}
		if (!value.starts_with(prefixOf(scheme_)) || !value.contains('=')) {
			continue;
		}
		value.remove_prefix(prefixOf(scheme_).size());
		const std::string_view name = next(value, '=');
		const auto speed = [&](std::string_view of, int &where) {
			const auto number = name == of ? numberIn(value) : std::nullopt;
			if (number && *number >= Speeds::kLeast && *number <= Speeds::kMost) {
				where = *number;
			}
		};
		speed("mouse-speed", speeds.mouse);
		speed("stick-speed", speeds.stick);
		speed("binoculars-speed", speeds.binoculars);
		if (const auto named = std::ranges::find(kAssistNames, value); name == "aim-assist" && scheme_ != Scheme::Menus && named != kAssistNames.end()) {
			assist = static_cast<sim::Assist>(named - kAssistNames.begin());
		}
		const auto at = std::ranges::find(kFileNames, name);
		const auto action = static_cast<Action>(at - kFileNames.begin());
		if (at != kFileNames.end() && changeable(action) && std::ranges::find(mine, action) != mine.end() && std::ranges::find(found, action, &std::pair<Action, std::string_view>::first) == found.end()) {
			found.emplace_back(action, value);
		}
	}
	// All of them, before any takes what another has at first.
	for (const auto &[action, value] : found) {
		clear(action, Device::Keyboard);
		clear(action, Device::Gamepad);
	}
	std::vector<Binding> taken;
	for (auto [action, value] : found) {
		for (std::size_t i = 0; i < kMostSources && !value.empty(); ++i) {
			const auto source = sourceIn(next(value, ' '));
			const bool free = source && std::ranges::none_of(rows_, [&](const Binding &row) { return row.source == *source && !changeable(row.action); }) &&
							  std::ranges::none_of(taken, [&](const Binding &row) { return row.source == *source && together(row.action, action); });
			if (free) {
				take(action, *source);
				taken.push_back({action, *source});
			}
		}
	}
}

Layout readLayout(const std::filesystem::path &file, Scheme scheme) {
	Layout out(scheme);
	out.read(textOf(file));
	return out;
}

std::string writeLayout(const std::filesystem::path &file, const Layout &layout) {
	std::string kept;
	const std::string old = textOf(file);
	for (std::string_view text = old; !text.empty();) {
		const std::string_view line = next(text, '\n');
		if (!line.empty() && !line.starts_with(prefixOf(layout.scheme()))) {
			kept += std::string(line) + "\n";
		}
	}
	std::error_code error;
	std::filesystem::create_directories(file.parent_path(), error);
	if (error) {
		return file.parent_path().string() + ": " + error.message();
	}
	auto temporary = file;
	temporary += ".new";
	{
		std::ofstream out(temporary, std::ios::binary);
		out << kept << layout.write();
		if (!out.flush()) {
			return "cannot write " + temporary.string();
		}
	}
	std::filesystem::rename(temporary, file, error);
	return error ? error.message() : std::string();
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
	case Action::Nearer: return "Zoom in";
	case Action::Farther: return "Zoom out";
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
	case Action::Quit: return "Quit (asks first)";
	case Action::Up: return "Pages: up";
	case Action::Down: return "Pages: down";
	case Action::PageLeft: return "Pages: left";
	case Action::PageRight: return "Pages: right";
	case Action::Choose: return "Pages: choose";
	case Action::Leave: return "Pages: back";
	case Action::Center: return "Map: to player";
	case Action::ZoomOut: return "Map: zoom out";
	case Action::ZoomIn: return "Map: zoom in";
	case Action::MenuUp: return "Up";
	case Action::MenuDown: return "Down";
	case Action::MenuLeft: return "Left";
	case Action::MenuRight: return "Right";
	case Action::MenuCross: return "Cross: choose";
	case Action::MenuCircle: return "Circle: back";
	case Action::MenuSquare: return "Square";
	case Action::MenuTriangle: return "Triangle";
	case Action::MenuL: return "L";
	case Action::MenuR: return "R";
	case Action::MenuStart: return "Start";
	case Action::MenuSelect: return "Select";
	case Action::MenuRestart: return "Start over";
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
	case Source::Kind::MouseButton: return source.code == SDL_BUTTON_LEFT ? "Left mouse" : source.code == SDL_BUTTON_RIGHT ? "Right mouse" : source.code == SDL_BUTTON_MIDDLE ? "Middle mouse" : std::format("Mouse {}", source.code);
	case Source::Kind::MouseMotion: return "Mouse";
	case Source::Kind::Wheel: return source.code == 1 ? "Wheel up" : "Wheel down";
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

std::optional<Source> sourceOf(const SDL_Event &event) {
	switch (event.type) {
	case SDL_EVENT_KEY_DOWN: return event.key.repeat ? std::nullopt : std::optional(key(event.key.scancode));
	case SDL_EVENT_MOUSE_BUTTON_DOWN: return mouse(event.button.button);
	case SDL_EVENT_MOUSE_WHEEL: return event.wheel.y == 0 ? std::nullopt : std::optional(wheel(event.wheel.y > 0 ? 1 : 2));
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN: return button(static_cast<SDL_GamepadButton>(event.gbutton.button));
	case SDL_EVENT_GAMEPAD_AXIS_MOTION:
		if (event.gaxis.value > kPulled && (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
			return trigger(static_cast<SDL_GamepadAxis>(event.gaxis.axis));
		}
		return std::nullopt;
	default: return std::nullopt;
	}
}

std::vector<Action> actionsOf(const Layout &layout, const SDL_Event &event) {
	std::vector<Action> out;
	if (const auto source = sourceOf(event)) {
		for (const Binding &binding : layout.rows()) {
			if (binding.source == *source) {
				out.push_back(binding.action);
			}
		}
	}
	return out;
}

bool isHeld(const Held &held, const Source &source) {
	const auto code = static_cast<std::size_t>(source.code);
	switch (source.kind) {
	case Source::Kind::Key: return held.keys[code];
	case Source::Kind::MouseButton: return (held.mouse & SDL_BUTTON_MASK(source.code)) != 0;
	case Source::Kind::Wheel: return (held.wheel >> code & 1) != 0;
	case Source::Kind::Button: return (held.buttons >> code & 1) != 0;
	case Source::Kind::Trigger: return held.axes[code] > kPulled;
	case Source::Kind::MouseMotion:
	case Source::Kind::Stick: break;
	}
	return false;
}

bool isHeld(const Layout &layout, const Held &held, Action action) {
	return std::ranges::any_of(layout.rows(), [&](const Binding &binding) { return binding.action == action && isHeld(held, binding.source); });
}

void Look::mouse(float right, float down, float speed) {
	constexpr float kEach = 8;
	x += right * kEach * speed;
	y -= down * kEach * speed;
}

sim::Input inputOf(const Layout &layout, const Held &held, Look &look, float slower) {
	const auto on = [&](Action action) { return isHeld(layout, held, action); };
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
	input.zoomIn = on(Action::Nearer);
	input.zoomOut = on(Action::Farther);
	if (layout.scheme() == Scheme::Modern) {
		const float speed = static_cast<float>(layout.speeds.stick) / 10 * slower;
		input.twoSticks = true;
		look.x += lookRate(held.axes[SDL_GAMEPAD_AXIS_RIGHTX], kAcross * sim::rules::kStep) * speed;
		look.y -= lookRate(held.axes[SDL_GAMEPAD_AXIS_RIGHTY], kUpward * sim::rules::kStep) * speed;
		input.lookX = take(look.x);
		input.lookY = take(look.y);
	} else {
		look = {};
	}
	return input;
}

std::string hint(const Layout &layout, Device device) {
	for (const Binding &row : layout.rows()) {
		if (row.action == Action::Help && row.source.device() == device) {
			return nameOf(row.source) + ": controls";
		}
	}
	return {};
}

}  // namespace socom::platform
