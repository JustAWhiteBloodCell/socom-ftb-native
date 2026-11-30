#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "sim/simulation.h"

namespace socom::platform {

// How the player is steered: with one stick as on a PSP, or with a stick or keys to go and a mouse or another stick to look.
enum class Scheme : std::uint8_t { Modern, Legacy };
enum class Device : std::uint8_t { Keyboard, Gamepad };

// All that keys and buttons can do in a mission.
enum class Action : std::uint8_t {
	Move, Forward, Back, Left, Right, StepLeft, StepRight, Look, Fire, Lock, Reload, Stance, LookAround, Circle, Mode, Aside,
	Map, Pause, Help, Hud, Overlay, Picture, Save, Load, Slow, Normal, Fast, Quit,
	Up, Down, PageLeft, PageRight, Choose, Leave, Center, ZoomOut, ZoomIn,
};

struct Source {
	// Of an axis, the half above its middle: a trigger. A stick is its first axis.
	enum class Kind : std::uint8_t { Key, MouseButton, MouseMotion, Button, Trigger, Stick };
	Kind kind;
	int code = 0;
	bool operator==(const Source &) const = default;
	[[nodiscard]] Device device() const { return kind <= Kind::MouseMotion ? Device::Keyboard : Device::Gamepad; }
};

struct Binding {
	Action action;
	Source source;
};

// The one table, for reading the input and for telling the player of it.
[[nodiscard]] std::span<const Binding> bindings(Scheme scheme);
[[nodiscard]] std::string_view nameOf(Action action, Scheme scheme);
[[nodiscard]] std::string nameOf(const Source &source);

// What the event's key or button does when it goes down. Nothing for other events.
[[nodiscard]] std::vector<Action> actionsOf(Scheme scheme, const SDL_Event &event);

// What is held.
struct Held {
	std::array<bool, SDL_SCANCODE_COUNT> keys{};
	std::uint32_t mouse = 0;  // as SDL_GetMouseState says
	std::uint64_t buttons = 0;  // a bit for each of SDL_GamepadButton
	std::array<std::int16_t, SDL_GAMEPAD_AXIS_COUNT> axes{};
};
[[nodiscard]] bool isHeld(Scheme scheme, const Held &held, Action action);

// What is to be looked at that no step has taken yet, in hundredths of a degree to the right and up.
struct Look {
	float x = 0, y = 0;
	void mouse(float right, float down);
};

// What one step of the simulation is given. Takes whole hundredths of the look.
[[nodiscard]] sim::Input inputOf(Scheme scheme, const Held &held, Look &look);

// Lines that tell what all of a device does.
[[nodiscard]] std::vector<std::string> help(Scheme scheme, Device device);
// One that tells how to see them.
[[nodiscard]] std::string hint(Scheme scheme, Device device);

}  // namespace socom::platform
