#include "platform/controls_page.h"

#include <algorithm>
#include <format>
#include <iterator>

namespace socom::platform {

namespace {

constexpr std::size_t kName = 17, kValue = 18;

std::size_t rowsOf(std::size_t items) { return (items + 1) / 2; }

// What the page itself is told by an event.
enum class Key { None, Up, Down, Left, Right, Choose, Clear, Restore, Close };
Key keyOf(const SDL_Event &event) {
	if (event.type == SDL_EVENT_KEY_DOWN) {
		// Held, it goes on moving.
		switch (event.key.scancode) {
		case SDL_SCANCODE_UP: return Key::Up;
		case SDL_SCANCODE_DOWN: return Key::Down;
		case SDL_SCANCODE_LEFT: return Key::Left;
		case SDL_SCANCODE_RIGHT: return Key::Right;
		default: break;
		}
		if (event.key.repeat) {
			return Key::None;
		}
		switch (event.key.scancode) {
		case SDL_SCANCODE_RETURN: return Key::Choose;
		case SDL_SCANCODE_BACKSPACE: return Key::Clear;
		case SDL_SCANCODE_DELETE: return Key::Restore;
		case SDL_SCANCODE_F2:
		case SDL_SCANCODE_ESCAPE: return Key::Close;
		default: return Key::None;
		}
	}
	if (event.type == SDL_EVENT_MOUSE_WHEEL) {
		return event.wheel.y > 0 ? Key::Up : event.wheel.y < 0 ? Key::Down : Key::None;
	}
	if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
		return event.button.button == SDL_BUTTON_LEFT ? Key::Choose : event.button.button == SDL_BUTTON_RIGHT ? Key::Close : Key::None;
	}
	if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
		switch (event.gbutton.button) {
		case SDL_GAMEPAD_BUTTON_DPAD_UP: return Key::Up;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return Key::Down;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Key::Left;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Key::Right;
		case SDL_GAMEPAD_BUTTON_SOUTH: return Key::Choose;
		case SDL_GAMEPAD_BUTTON_WEST: return Key::Clear;
		case SDL_GAMEPAD_BUTTON_NORTH: return Key::Restore;
		case SDL_GAMEPAD_BUTTON_EAST:
		case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return Key::Close;
		default: return Key::None;
		}
	}
	return Key::None;
}

std::vector<std::string> keysOf(Device device) {
	if (device == Device::Keyboard) {
		return {"Arrows or wheel. Enter or click changes, right closes.", "Backspace takes away, Delete restores, Escape closes."};
	}
	return {"Pad: choose. A / cross changes, X / square takes away.", "Y / triangle restores, B / circle or R stick closes."};
}

}  // namespace

std::vector<ControlsPage::Item> ControlsPage::items(Device device) const {
	std::vector<Item> out;
	if (layout_.scheme() == Scheme::Modern) {
		out.push_back(device == Device::Keyboard ? Item{Item::Kind::Speed, {}, &Speeds::mouse, "Mouse speed"} : Item{Item::Kind::Speed, {}, &Speeds::stick, "Stick speed"});
		out.push_back({Item::Kind::Speed, {}, &Speeds::binoculars, "With binoculars"});
	}
	if (layout_.scheme() != Scheme::Menus) {
		out.push_back({Item::Kind::Assist, {}, nullptr, "Aim assist"});
	}
	for (const Action action : layout_.actions()) {
		// What cannot be changed is only told of where there is something.
		if (Layout::changeable(action) || std::ranges::any_of(layout_.rows(), [&](const Binding &row) { return row.action == action && row.source.device() == device; })) {
			out.push_back({Item::Kind::Action, action, nullptr, std::string(nameOf(action, layout_.scheme()))});
		}
	}
	out.push_back({Item::Kind::Reset, {}, nullptr, "All as at first"});
	return out;
}

std::string ControlsPage::valueOf(const Item &item, Device device) const {
	if (item.kind == Item::Kind::Speed) {
		return std::format("{}%", layout_.speeds.*item.speed * 10);
	}
	if (item.kind == Item::Kind::Assist) {
		return std::string(nameOf(layout_.assist));
	}
	if (item.kind == Item::Kind::Reset) {
		return {};
	}
	std::string out;
	for (const Binding &row : layout_.rows()) {
		if (row.action != item.action || row.source.device() != device) {
			continue;
		}
		const std::string name = nameOf(row.source);
		// Others that do the same are told of as far as there is room.
		if (out.empty() || out.size() + 2 + name.size() <= kValue) {
			out += (out.empty() ? "" : ", ") + name;
		}
	}
	return out.empty() ? "-" : out.substr(0, kValue);
}

void ControlsPage::show(Device device) {
	device_ = device;
	at_ = std::min(at_, items(device).size() - 1);
	waiting_ = false;
	message_.clear();
}

void ControlsPage::move(int by) {
	const auto count = static_cast<int>(items(device_).size());
	at_ = static_cast<std::size_t>((static_cast<int>(at_) + by + count) % count);
}

void ControlsPage::change(int by) {
	const Item item = items(device_)[at_];
	if (item.kind == Item::Kind::Assist) {
		const int wanted = std::clamp(static_cast<int>(layout_.assist) + by, 0, static_cast<int>(sim::Assist::Game));
		changed_ = changed_ || wanted != static_cast<int>(layout_.assist);
		layout_.assist = static_cast<sim::Assist>(wanted);
		return;
	}
	if (item.kind != Item::Kind::Speed && listed_) {
		return;
	}
	if (item.kind != Item::Kind::Speed) {
		// To the other column.
		const std::size_t count = items(device_).size(), rows = rowsOf(count), other = at_ < rows ? at_ + rows : at_ - rows;
		at_ = std::min(other, count - 1);
		return;
	}
	int &speed = layout_.speeds.*item.speed;
	const int wanted = std::clamp(speed + by, Speeds::kLeast, Speeds::kMost);
	changed_ = changed_ || wanted != speed;
	speed = wanted;
}

void ControlsPage::choose() {
	const Item item = items(device_)[at_];
	if (item.kind == Item::Kind::Reset) {
		layout_ = Layout(layout_.scheme());
		changed_ = true;
		message_ = "All is as it was at first.";
	} else if (item.kind == Item::Kind::Action) {
		waiting_ = Layout::changeable(item.action);
		message_ = waiting_ ? "" : item.name + " cannot be changed.";
	}
}

ControlsPage::Result ControlsPage::handle(const SDL_Event &event) {
	const auto source = sourceOf(event);
	if (waiting_) {
		const Item item = items(device_)[at_];
		// Of the other device it is not meant.
		if (!source || source->device() != device_) {
			return Result::Stays;
		}
		waiting_ = false;
		// What opens and closes this page leaves it as it was.
		if (*source == Source{Source::Kind::Key, SDL_SCANCODE_ESCAPE} || *source == Source{Source::Kind::Key, SDL_SCANCODE_F2} ||
			*source == Source{Source::Kind::Button, SDL_GAMEPAD_BUTTON_RIGHT_STICK}) {
			return Result::Stays;
		}
		const bool done = layout_.bind(item.action, *source);
		changed_ = changed_ || done;
		message_ = done ? item.name + ": " + nameOf(*source) : nameOf(*source) + " cannot be used.";
		return Result::Stays;
	}
	// A trigger is for nothing here, but to be chosen.
	if (source && source->device() != device_) {
		show(source->device());
		return Result::Stays;
	}
	const Key key = keyOf(event);
	if (key != Key::None) {
		message_.clear();
	}
	const Item item = items(device_)[at_];
	switch (key) {
	case Key::None: break;
	case Key::Up: move(-1); break;
	case Key::Down: move(1); break;
	case Key::Left: change(-1); break;
	case Key::Right: change(1); break;
	case Key::Choose: choose(); break;
	case Key::Clear:
		if (item.kind == Item::Kind::Action && Layout::changeable(item.action)) {
			layout_.clear(item.action, device_);
			changed_ = true;
		}
		break;
	case Key::Restore:
		if (item.kind == Item::Kind::Action) {
			layout_.reset(item.action, device_);
		} else if (item.kind == Item::Kind::Speed) {
			layout_.speeds.*item.speed = Speeds{}.*item.speed;
		} else if (item.kind == Item::Kind::Assist) {
			layout_.assist = sim::Assist::Game;
		}
		changed_ = true;
		break;
	case Key::Close: return Result::Closed;
	}
	return Result::Stays;
}

std::string ControlsPage::title(Device device) const {
	return std::format("Controls: {}, {}", layout_.scheme() == Scheme::Modern ? "modern" : layout_.scheme() == Scheme::Legacy ? "legacy, as on a PSP" : "the menus", device == Device::Keyboard ? "keyboard and mouse" : "gamepad");
}

std::string ControlsPage::cell(const Item &item, Device device, bool here) const {
	return std::format("{}{:<{}} {}", here ? '+' : ' ', item.name, kName, here && waiting_ ? "press it" : valueOf(item, device));
}

std::vector<std::string> ControlsPage::lines(Device device) const {
	const std::vector<Item> all = items(device);
	std::vector<std::string> out{title(device), ""};
	const std::size_t rows = rowsOf(all.size());
	const auto cellAt = [&](std::size_t at) { return at >= all.size() ? std::string() : cell(all[at], device, at == at_ && device == device_); };
	for (std::size_t i = 0; i < rows; ++i) {
		out.push_back(std::format("{:<{}} {}", cellAt(i), kName + kValue + 2, cellAt(i + rows)));
	}
	out.push_back(message_);
	if (layout_.scheme() != Scheme::Menus) {
		out.emplace_back("In the wheel: fire, orders, lock, act and stance choose from it.");
	}
	std::ranges::copy(keysOf(device), std::back_inserter(out));
	return out;
}

ControlsPage::List ControlsPage::list(std::size_t rows) {
	const std::vector<Item> all = items(device_);
	listed_ = true;
	shown_ = std::min(rows, all.size());
	// As little as shows the focus.
	top_ = std::min({std::max(top_, at_ + 1 >= shown_ ? at_ + 1 - shown_ : 0), at_, all.size() - shown_});
	List out{title(device_), message_, {}, at_ - top_, keysOf(device_)};
	for (std::size_t i = top_; i < top_ + shown_; ++i) {
		out.rows.push_back(cell(all[i], device_, i == at_));
	}
	return out;
}

bool ControlsPage::point(std::size_t row) {
	if (waiting_ || row >= shown_) {
		return false;
	}
	at_ = std::min(top_ + row, items(device_).size() - 1);
	return true;
}

}  // namespace socom::platform
