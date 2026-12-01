#include "menu_input.h"

#include "ui/player.h"

namespace socom::apps {

using platform::Action;

namespace {

std::uint32_t buttonOf(Action action) {
	switch (action) {
	case Action::MenuUp: return ui::kUp;
	case Action::MenuDown: return ui::kDown;
	case Action::MenuLeft: return ui::kLeft;
	case Action::MenuRight: return ui::kRight;
	case Action::MenuCross: return ui::kCross;
	case Action::MenuCircle: return ui::kCircle;
	case Action::MenuSquare: return ui::kSquare;
	case Action::MenuTriangle: return ui::kTriangle;
	case Action::MenuL: return ui::kLeftShoulder;
	case Action::MenuR: return ui::kRightShoulder;
	case Action::MenuStart: return ui::kStart;
	case Action::MenuSelect: return ui::kSelect;
	default: return 0;
	}
}

}  // namespace

std::uint32_t menuButtons(std::span<const Action> actions) {
	std::uint32_t out = 0;
	for (const Action action : actions) {
		out |= buttonOf(action);
	}
	return out;
}

std::uint32_t menuHeld(const platform::Layout &layout, const platform::Held &held) {
	std::uint32_t out = 0;
	for (const platform::Binding &row : layout.rows()) {
		if (platform::isHeld(held, row.source)) {
			out |= buttonOf(row.action);
		}
	}
	return out;
}

}  // namespace socom::apps
