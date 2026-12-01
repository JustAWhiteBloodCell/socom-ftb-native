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
	void show(Device device);

private:
	struct Item {
		enum class Kind { Speed, Action, Reset };
		Kind kind;
		Action action{};
		int Speeds::*speed = nullptr;
		std::string name;
	};
	[[nodiscard]] std::vector<Item> items(Device device) const;
	[[nodiscard]] std::string valueOf(const Item &item, Device device) const;
	void move(int by);
	void change(int by);
	void choose();

	Layout &layout_;
	Device device_ = Device::Keyboard;
	std::size_t at_ = 0;
	bool waiting_ = false;  // for what is to be pressed
	bool changed_ = false;
	std::string message_;
};

}  // namespace socom::platform
