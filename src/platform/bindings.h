#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "sim/simulation.h"

namespace socom::platform {

// How the player is steered: with one stick as on a PSP, or with a stick or keys to go and a mouse or another stick to look. The menus have keys of their own.
enum class Scheme : std::uint8_t { Modern, Legacy, Menus };
enum class Device : std::uint8_t { Keyboard, Gamepad };

// All that keys and buttons can do, in a mission and in the menus.
enum class Action : std::uint8_t {
	Move, Forward, Back, Left, Right, StepLeft, StepRight, Look, Fire, Lock, Reload, Stance, LookAround, Circle, Mode, Aside, Nearer, Farther,
	Map, Pause, Help, Hud, Overlay, Picture, Save, Load, Slow, Normal, Fast, Quit,
	Up, Down, PageLeft, PageRight, Choose, Leave, Center, ZoomOut, ZoomIn,
	MenuUp, MenuDown, MenuLeft, MenuRight, MenuCross, MenuCircle, MenuSquare, MenuTriangle, MenuL, MenuR, MenuStart, MenuSelect, MenuRestart,
};

struct Source {
	// Of an axis, the half above its middle: a trigger. A stick is its first axis. Of the wheel, 1 is up and 2 down.
	enum class Kind : std::uint8_t { Key, MouseButton, MouseMotion, Wheel, Button, Trigger, Stick };
	Kind kind;
	int code = 0;
	bool operator==(const Source &) const = default;
	[[nodiscard]] Device device() const { return kind <= Kind::Wheel ? Device::Keyboard : Device::Gamepad; }
};

struct Binding {
	Action action;
	Source source;
	bool operator==(const Binding &) const = default;
};

// In tenths of the usual. Those of binoculars are of the others.
struct Speeds {
	static constexpr int kLeast = 1, kMost = 40;
	int mouse = 10, stick = 10, binoculars = 5;
	bool operator==(const Speeds &) const = default;
};

// What the player steers with: the one table, for reading the input and for telling the player of it.
class Layout {
public:
	// As it is before the player changes it. Wherever one is wanted, a scheme is one.
	Layout(Scheme scheme);

	[[nodiscard]] Scheme scheme() const { return scheme_; }
	// By action.
	[[nodiscard]] std::span<const Binding> rows() const { return rows_; }
	// What the scheme has, each once.
	[[nodiscard]] std::vector<Action> actions() const;
	// Sticks and the mouse's motion, and the way to the page where the rest is changed, stay.
	[[nodiscard]] static bool changeable(Action action);

	// Puts it in place of the action's others of its kind, and takes it from actions that are used at the same time.
	// False if it belongs to what cannot be changed.
	[[nodiscard]] bool bind(Action action, Source source);
	// Takes away all of a device.
	void clear(Action action, Device device);
	// The action has what it had at first, and others have not.
	void reset(Action action, Device device);

	// Lines for a file. What is not understood in one, or cannot be, is left as it is.
	[[nodiscard]] std::string write() const;
	void read(std::string_view text);

	Speeds speeds;
	sim::Assist assist = sim::Assist::Game;  // of target lock, in missions
	bool operator==(const Layout &) const = default;

private:
	void take(Action action, Source source);

	Scheme scheme_;
	std::vector<Binding> rows_;
};

// The player's, as a file has it; without one, or where it is damaged, as it is at first.
[[nodiscard]] Layout readLayout(const std::filesystem::path &file, Scheme scheme);
// Replaces the file at once, and leaves other schemes in it as they are. Says why not, or nothing.
[[nodiscard]] std::string writeLayout(const std::filesystem::path &file, const Layout &layout);

[[nodiscard]] std::string_view nameOf(Action action, Scheme scheme);
[[nodiscard]] std::string_view nameOf(sim::Assist assist);
[[nodiscard]] std::string nameOf(const Source &source);

// What goes down with the event. Of an axis, when it is far enough.
[[nodiscard]] std::optional<Source> sourceOf(const SDL_Event &event);
// What the event's key or button does when it goes down. Nothing for other events.
[[nodiscard]] std::vector<Action> actionsOf(const Layout &layout, const SDL_Event &event);

// What is held, or turned.
struct Held {
	std::array<bool, SDL_SCANCODE_COUNT> keys{};
	std::uint32_t mouse = 0;  // as SDL_GetMouseState says
	std::uint32_t wheel = 0;  // turned: a bit for each way
	std::uint64_t buttons = 0;  // a bit for each of SDL_GamepadButton
	std::array<std::int16_t, SDL_GAMEPAD_AXIS_COUNT> axes{};
};
[[nodiscard]] bool isHeld(const Held &held, const Source &source);
[[nodiscard]] bool isHeld(const Layout &layout, const Held &held, Action action);

// What is to be looked at that no step has taken yet, in hundredths of a degree to the right and up.
struct Look {
	float x = 0, y = 0;
	void mouse(float right, float down, float speed = 1);
};

// What one step of the simulation is given. Takes whole hundredths of the look. slower: what sticks look by, of the player's speed.
[[nodiscard]] sim::Input inputOf(const Layout &layout, const Held &held, Look &look, float slower = 1);

// Tells how to see what all keys and buttons do.
[[nodiscard]] std::string hint(const Layout &layout, Device device);

}  // namespace socom::platform
