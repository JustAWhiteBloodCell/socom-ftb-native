#include "ftb1_scene.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <utility>

#include "formats/names.h"

namespace socom::apps {

namespace {

// Shared numbers of commands that are Fireteam Bravo 1's alone in what they do, or not named in formats::Op.
constexpr std::uint16_t kFade = 0x4A;  // an object's colour towards another over some seconds
constexpr std::uint32_t kStepsPerSecond = 60;
// Requests of command 44 (docs/re/ftb1.md, the main menu): taking a menu, with its node as the symbol of operand 1; and writing a text,
// into the object of operand 2, its characters from the fourth byte of operand 3 on, up to a 0.
constexpr std::uint32_t kTakeMenu = 0x7F525F5E, kCaption = 0xC939B77F;
constexpr std::size_t kArgument = 1, kObject = 2, kText = 3, kTextSkip = 3;
// Opening the keyboard (docs/re/ftb1.md, the screen keyboard): the symbol of the variable in byte 2 of operand 3; the prompt, the variable's
// name and the keyboard's name in sixteen words each from operand 4, with two words between the second and third; then eight numbers: the
// most characters second, the symbols of the scripts of Enter with a line and with none sixth and seventh.
constexpr std::uint32_t kKeyboard = 0xC6450278;
constexpr std::size_t kKeyboardVariable = 3, kVariableByte = 2, kPrompt = 4, kNameWords = 16, kKeyboardName = 38, kMost = 55, kEntered = 59, kNone = 60,
					  kKeyboardOperands = 62;
// Whether a variable holds a line (asked of the profile's name; likely).
constexpr std::uint32_t kHoldsLine = 0xA0BC6092;

std::string textOf(std::span<const std::uint32_t> words, std::size_t skip = kTextSkip) {
	std::string out;
	for (std::size_t i = skip; i < 4 * words.size(); ++i) {
		const auto c = static_cast<char>(words[i / 4] >> (8 * (i % 4)));
		if (c == '\0') {
			break;
		}
		out.push_back(c);
	}
	return out;
}

}  // namespace

class Ftb1Scene::Machine final : public script::Machine {
public:
	explicit Machine(Ftb1Scene &scene) : scene_(scene) {}

	Done run(script::State &, const formats::Script &script, const formats::Command &command) override {
		const auto &operands = command.operands;
		if (command.is(formats::Op::Active) && !operands.empty()) {
			// The high half is the place of the object among the script's, whose first is the scene itself; the low half 1 shows it and 0 hides it.
			const std::size_t object = operands[0] >> 16;
			const auto found = object < script.objects.size() ? scene_.objects_.find(script.objects[object]) : scene_.objects_.end();
			if (found == scene_.objects_.end()) {
				++scene_.asked_.objects;
			} else {
				found->second.shown = (operands[0] & 0xFFFF) != 0;
			}
			return Done::Yes;
		}
		if (command.number == kFade && operands.size() > 2) {
			// Its colours are not drawn yet; it takes its time, as the scripts after it wait for it.
			const float seconds = std::bit_cast<float>(operands[2]);
			pause = std::isfinite(seconds) && seconds > 0 && seconds < 60 ? static_cast<std::uint32_t>(std::lround(seconds * kStepsPerSecond)) : 0;
			++scene_.asked_.commands[command.number];
			return Done::Yes;
		}
		if (command.is(formats::Op::Program) && !operands.empty()) {
			const std::size_t name = operands[0];
			const std::uint32_t request = name < script.symbols.size() ? script.symbols[name] : 0;
			if (request == kTakeMenu && operands.size() > kArgument && operands[kArgument] < script.symbols.size() &&
				scene_.take(script.symbols[operands[kArgument]])) {
				return Done::Yes;
			}
			if (request == kCaption && operands.size() > kText && operands[kObject] < script.objects.size()) {
				scene_.captions_[script.objects[operands[kObject]]] = textOf(std::span(operands).subspan(kText));
				return Done::Yes;
			}
			if (request == kKeyboard && scene_.openKeyboard(script, operands)) {
				return Done::Yes;
			}
			++scene_.asked_.requests[request];
			return Done::Yes;
		}
		++scene_.asked_.commands[command.number];
		return Done::Yes;
	}

	bool test(script::State &, const formats::Script &script, const formats::Command &command) override {
		const auto &operands = command.operands;
		const auto symbol = [&](std::size_t at) { return at < operands.size() && operands[at] < script.symbols.size() ? script.symbols[operands[at]] : 0; };
		if (command.is(formats::Op::Program) && symbol(0) == kHoldsLine) {
			const std::string *held = scene_.line(symbol(1));
			return held != nullptr && !held->empty();
		}
		if (command.is(formats::Op::Program)) {
			++scene_.asked_.requests[symbol(0)];
		} else {
			++scene_.asked_.commands[command.number];
		}
		return false;
	}

private:
	Ftb1Scene &scene_;
};

Ftb1Scene::Ftb1Scene(const formats::Program &program, std::map<std::uint32_t, formats::Apart> objects, std::span<const std::pair<std::uint32_t, std::uint32_t>> variables,
					 std::vector<formats::UiMenu> menus, std::map<std::string, Keyboard, std::less<>> keyboards)
	: program_(program), objects_(std::move(objects)), menus_(std::move(menus)), keyboards_(std::move(keyboards)) {
	for (const auto &[name, value] : variables) {
		state_.set(name, value);
	}
	for (const auto &[name, keyboard] : keyboards_) {
		if (const auto found = objects_.find(keyboard.object); found != objects_.end()) {
			found->second.shown = false;
		}
	}
	script::Runner(program_).load(state_);
	showStates();
}

std::uint32_t Ftb1Scene::stateOf(std::uint32_t button, State state) {
	static constexpr std::array<std::string_view, 4> kNames{"Normal", "Active", "Pressed", "Disabled"};
	return formats::partOf(button, formats::nameHash(kNames[static_cast<std::size_t>(state)]));
}

const formats::UiMenu *Ftb1Scene::menu() const {
	const auto found = std::ranges::find(menus_, menu_, &formats::UiMenu::node);
	return menu_ == 0 || found == menus_.end() ? nullptr : &*found;
}

bool Ftb1Scene::take(std::uint32_t node) {
	const auto found = std::ranges::find(menus_, node, &formats::UiMenu::node);
	if (node == 0 || found == menus_.end()) {
		return false;
	}
	menu_ = node;
	if (!highlight(0)) {
		++asked_.scripts;
	}
	return true;
}

bool Ftb1Scene::highlight(std::size_t button) {
	const formats::UiMenu *taken = menu();
	if (taken == nullptr || button >= taken->buttons.size()) {
		return true;
	}
	highlighted_ = button;
	showStates();
	return later(taken->buttons[button].script(true, formats::kHighlighted));
}

bool Ftb1Scene::later(std::uint32_t script) {
	if (script == 0) {
		return true;
	}
	if (!std::ranges::contains(program_.scripts, script, &formats::Script::name)) {
		return false;
	}
	pending_.push_back(script);
	return true;
}

bool Ftb1Scene::move(int by) {
	const formats::UiMenu *taken = menu();
	if (taken == nullptr || taken->buttons.empty()) {
		return true;
	}
	const auto count = static_cast<std::ptrdiff_t>(taken->buttons.size());
	const std::ptrdiff_t to = ((static_cast<std::ptrdiff_t>(highlighted_) + by) % count + count) % count;
	return highlight(static_cast<std::size_t>(to));
}

bool Ftb1Scene::press(std::uint32_t event) {
	const formats::UiMenu *taken = menu();
	if (taken == nullptr || highlighted_ >= taken->buttons.size()) {
		return true;
	}
	return later(taken->buttons[highlighted_].script(false, event));
}

bool Ftb1Scene::openKeyboard(const formats::Script &script, std::span<const std::uint32_t> operands) {
	const auto symbol = [&](std::uint32_t at) { return at < script.symbols.size() ? script.symbols[at] : 0; };
	if (operands.size() < kKeyboardOperands) {
		return false;
	}
	const auto found = keyboards_.find(textOf(operands.subspan(kKeyboardName, kNameWords), 0));
	if (found == keyboards_.end()) {
		return false;
	}
	typing_.emplace(Typing{Ftb1Keyboard(found->second.keys, operands[kMost], found->second.other), textOf(operands.subspan(kPrompt, kNameWords), 0),
						   found->second.object, found->second.otherObject, symbol((operands[kKeyboardVariable] >> (8 * kVariableByte)) & 0xFF), symbol(operands[kEntered]), symbol(operands[kNone])});
	show(typing_->object, true);
	return true;
}

void Ftb1Scene::show(std::uint32_t object, bool shown) {
	if (const auto found = objects_.find(object); found != objects_.end()) {
		found->second.shown = shown;
	}
}

void Ftb1Scene::moveKey(int across, int down) {
	if (typing_) {
		typing_->keyboard.move(across, down);
	}
}

bool Ftb1Scene::pressKey() {
	if (!typing_) {
		return true;
	}
	const bool switched = typing_->keyboard.switched();
	const Ftb1Keyboard::Done done = typing_->keyboard.press();
	if (done == Ftb1Keyboard::Done::NotDone) {
		++asked_.keys;
	}
	if (typing_->keyboard.switched() != switched) {
		show(typing_->object, false);
		std::swap(typing_->object, typing_->otherObject);
		show(typing_->object, true);
	}
	if (done != Ftb1Keyboard::Done::Enter && done != Ftb1Keyboard::Done::Exit) {
		return true;
	}
	const Typing closed = std::move(*typing_);
	typing_.reset();
	show(closed.object, false);
	if (done == Ftb1Keyboard::Done::Exit || closed.keyboard.line().empty()) {
		return later(closed.none);
	}
	lines_[closed.variable] = closed.keyboard.line();
	return later(closed.entered);
}

const std::string *Ftb1Scene::line(std::uint32_t variable) const {
	const auto found = lines_.find(variable);
	return found == lines_.end() ? nullptr : &found->second;
}

const std::string *Ftb1Scene::caption(std::uint32_t node) const {
	const auto found = captions_.find(node);
	return found == captions_.end() ? nullptr : &found->second;
}

void Ftb1Scene::showStates() {
	const formats::UiMenu *taken = menu();
	for (const formats::UiMenu &menu : menus_) {
		for (std::size_t i = 0; i < menu.buttons.size(); ++i) {
			const bool active = taken == &menu && i == highlighted_;
			for (const State state : {State::Normal, State::Active, State::Pressed, State::Disabled}) {
				const auto found = objects_.find(stateOf(menu.buttons[i].node, state));
				if (found != objects_.end()) {
					found->second.shown = state == (active ? State::Active : State::Normal);
				}
			}
		}
	}
}

bool Ftb1Scene::open(std::span<const std::uint32_t> scripts) {
	bool all = true;
	for (const std::uint32_t name : scripts) {
		all = script::Runner(program_).start(state_, name) && all;
	}
	return all;
}

void Ftb1Scene::step() {
	// The program's own scripts, of the lists and the pad, start here: after those that scripts called in the step before, as the
	// profile page shows its list only if its script of being highlighted runs after the call that hides it (docs/re/ftb1.md).
	for (const std::uint32_t name : std::exchange(pending_, {})) {
		script::Runner(program_).start(state_, name);
	}
	Machine machine(*this);
	script::Runner(program_).step(state_, machine);
}

bool Ftb1Scene::shown(std::uint32_t object) const {
	// Each object is above fewer than all of them, so this ends.
	for (std::size_t left = objects_.size() + 1; object != 0 && left != 0; --left) {
		const auto found = objects_.find(object);
		if (found == objects_.end()) {
			return true;
		}
		if (!found->second.shown) {
			return false;
		}
		object = found->second.above;
	}
	return true;
}

}  // namespace socom::apps
