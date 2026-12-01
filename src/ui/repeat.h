#pragma once

#include "ui/player.h"

namespace socom::ui {

// Directions that are held count again, docs/re/ui-menus.md. Those of the other buttons only once, which is ours.
class Repeat {
public:
	static constexpr int kAfter = 25, kEvery = 8;  // steps of 1/60 s
	// One step: what is pressed again, of what is held. What was pressed just now is not in it.
	std::uint32_t step(std::uint32_t held) {
		held &= kUp | kDown | kLeft | kRight;
		const bool same = held != 0 && held == held_;
		held_ = held;
		left_ = !same ? kAfter : left_ == 0 ? kEvery : left_;
		if (held == 0 || --left_ > 0) {
			return 0;
		}
		return held;
	}

private:
	std::uint32_t held_ = 0;
	int left_ = kAfter;
};

}  // namespace socom::ui
