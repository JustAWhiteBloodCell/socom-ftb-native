#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <span>
#include <string>
#include <vector>

#include "ftb1_keyboard.h"
#include "formats/level.h"
#include "formats/program.h"
#include "formats/ui_scene.h"
#include "script/runner.h"

// What Fireteam Bravo 1's front end runs: the scripts of a scene of menus, which show and hide its objects (docs/re/ftb1.md, the front end).
namespace socom::apps {

class Ftb1Scene {
public:
	// A keyboard on the screen that the program can open, and the object that draws it, shown only while it is open; and the keyboard that
	// its key Switch1 changes to, with its own object, if it has one.
	struct Keyboard {
		formats::SoftKeyboard keys;
		std::uint32_t object = 0;
		std::optional<formats::SoftKeyboard> other;
		std::uint32_t otherObject = 0;
	};

	// objects: the scene's nodes that its scripts name, as the library found them, with whether each is shown at first; for the buttons of
	// menus also their nodes and their states' (stateOf). variables: what they start with, by their names' hashes. menus: the lists of
	// buttons that the program can be asked to take. keyboards: those that it can open, by the names that it gives them. The program
	// must outlive it.
	Ftb1Scene(const formats::Program &program, std::map<std::uint32_t, formats::Apart> objects, std::span<const std::pair<std::uint32_t, std::uint32_t>> variables = {},
			  std::vector<formats::UiMenu> menus = {}, std::map<std::string, Keyboard, std::less<>> keyboards = {});

	// The object of a button's node in one of its states (docs/re/ftb1.md, the main menu): each button's nodes of states have the same names.
	enum class State { Normal, Active, Pressed, Disabled };
	[[nodiscard]] static std::uint32_t stateOf(std::uint32_t button, State state);

	// Opens a dialog: starts the scripts that it names, as formats::dialogScripts gives them. False if one is not in the program.
	bool open(std::span<const std::uint32_t> scripts);
	// A step of 1/60 s of its scripts.
	void step();
	// Whether a node is drawn: it and those of the objects above it are shown. 0, below none of them, is.
	[[nodiscard]] bool shown(std::uint32_t object) const;

	// The list of buttons that the pad moves through: the last that the program was asked to take (request 7F525F5E with its node).
	// None before, or if it is not one of the menus.
	[[nodiscard]] const formats::UiMenu *menu() const;
	// Which of its buttons is highlighted.
	[[nodiscard]] std::size_t highlighted() const { return highlighted_; }
	// Moves the highlight by so many buttons, round at both ends, and starts the script of being highlighted of the button that it comes
	// to at the next step. False if that script is not in the program; true with no menu, where it does nothing.
	bool move(int by);
	// A button of the pad pressed: starts the highlighted button's script of it at the next step, if it has one. False if that is not
	// in the program.
	bool press(std::uint32_t event);
	// What the program last wrote into the text of a node (request CAPTION), or none.
	[[nodiscard]] const std::string *caption(std::uint32_t node) const;

	// The keyboard that the program opened (request C6450278), while it is open (docs/re/ftb1.md, the screen keyboard).
	struct Typing {
		Ftb1Keyboard keyboard;
		std::string prompt;
		std::uint32_t object = 0;    // that draws it: the first keyboard's, or after Switch1 the other's
		std::uint32_t otherObject = 0;
		std::uint32_t variable = 0;  // the hash of the one that takes the line
		std::uint32_t entered = 0;   // the script of Enter with a line
		std::uint32_t none = 0;      // and with none
	};
	[[nodiscard]] const Typing *typing() const { return typing_ ? &*typing_ : nullptr; }
	// Moves its cursor; nothing if none is open.
	void moveKey(int across, int down);
	// Cross on its key. Enter closes it and starts at the next step the script of Enter with a line, which goes into the variable, or
	// that of none; Exit closes it and starts that of none, the line not kept. Switch1 shows the other keyboard's object in place of its
	// own. False if that script is not in the program. A key whose work is not done here is told in asked().
	bool pressKey();
	// What the program's keyboard put into a variable, or none.
	[[nodiscard]] const std::string *line(std::uint32_t variable) const;
	// All of those lines, by the variables' hashes: what a kept profile holds.
	[[nodiscard]] const std::map<std::uint32_t, std::string> &lines() const { return lines_; }
	// Lines that the keyboards put in before, as a kept profile has them, in place of those there are.
	void restore(std::map<std::uint32_t, std::string> lines) { lines_ = std::move(lines); }

	// What its scripts asked for that is not done here yet: commands by their shared number, and of 44 the hash of the request,
	// with how often each was asked.
	struct Asked {
		std::map<std::uint16_t, std::uint32_t> commands;
		std::map<std::uint32_t, std::uint32_t> requests;
		std::uint32_t objects = 0;  // shown or hidden that are not in the scene
		std::uint32_t scripts = 0;  // started by the program's requests that are not in the program
		std::uint32_t keys = 0;     // presses of keys of the keyboard whose work is not done here
	};
	[[nodiscard]] const Asked &asked() const { return asked_; }
	[[nodiscard]] const script::State &scripts() const { return state_; }

private:
	class Machine;
	const formats::Program &program_;
	std::map<std::uint32_t, formats::Apart> objects_;
	script::State state_;
	Asked asked_;
	std::vector<formats::UiMenu> menus_;
	std::uint32_t menu_ = 0;  // by its node; 0 none
	std::size_t highlighted_ = 0;
	std::map<std::uint32_t, std::string> captions_;
	std::vector<std::uint32_t> pending_;  // scripts that the program starts at the next step
	std::map<std::string, Keyboard, std::less<>> keyboards_;
	std::optional<Typing> typing_;
	std::map<std::uint32_t, std::string> lines_;  // by the variable's hash

	// Request C6450278 in a script: opens the keyboard it names. False if it is not one of the keyboards.
	bool openKeyboard(const formats::Script &script, std::span<const std::uint32_t> operands);

	// Shows or hides an object of the scene; nothing if it is not one.
	void show(std::uint32_t object, bool shown);

	// Starts a script of a button at the next step; 0 is none. False if it is not in the program.
	bool later(std::uint32_t script);

	// Takes a menu: its first button highlighted, and its script started.
	bool take(std::uint32_t menu);
	bool highlight(std::size_t button);
	// Each button of every menu Normal, but the highlighted one of the menu taken, which is Active.
	void showStates();
};

}  // namespace socom::apps
