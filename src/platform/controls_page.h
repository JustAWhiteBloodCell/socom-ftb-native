#pragma once

#include <utility>

#include "platform/bindings.h"

namespace socom::platform {

// The page that shows what all keys and buttons do, and where the player changes it. As lines of text, without a window.
class ControlsPage {
public:
	explicit ControlsPage(Layout &layout) : layout_(layout) {}

	enum class Result { Stays, Closed };
	// An event while it is shown. Its own keys are always the same, so that it can be used whatever was changed.
	[[nodiscard]] Result handle(const SDL_Event &event);
	// Whether anything was changed since it was last asked.
	[[nodiscard]] bool takeChanged() { return std::exchange(changed_, false); }
	[[nodiscard]] std::vector<std::string> lines(Device device) const;
	[[nodiscard]] std::vector<std::string> lines() const { return lines(device_); }
	// The same for a list that shows so many rows: what is in them, and which of them has the focus.
	struct List {
		std::string title, message;
		std::vector<std::string> rows;
		std::size_t at = 0;
		std::vector<std::string> keys;  // what the page's own are for
	};
	[[nodiscard]] List list(std::size_t rows);
	// Puts the focus on a row of the list that was made last. False if there is none.
	bool point(std::size_t row);
	// Whether the next key or button is what is chosen.
	[[nodiscard]] bool waiting() const { return waiting_; }
	void show(Device device);

private:
	struct Item {
		enum class Kind { Speed, Assist, Action, Reset };
		Kind kind;
		Action action{};
		int Speeds::*speed = nullptr;
		std::string name;
	};
	[[nodiscard]] std::vector<Item> items(Device device) const;
	[[nodiscard]] std::string title(Device device) const;
	[[nodiscard]] std::string cell(const Item &item, Device device, bool here) const;
	[[nodiscard]] std::string valueOf(const Item &item, Device device) const;
	void move(int by);
	void change(int by);
	void choose();

	Layout &layout_;
	Device device_ = Device::Keyboard;
	std::size_t at_ = 0, top_ = 0, shown_ = 0;  // the last two of the list
	bool listed_ = false;  // it was the last to be shown
	bool waiting_ = false;  // for what is to be pressed
	bool changed_ = false;
	std::string message_;
};

}  // namespace socom::platform
