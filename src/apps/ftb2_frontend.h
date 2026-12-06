#pragma once

#include "frontend.h"

namespace socom::apps {

// Fireteam Bravo 2's: the menus of its UI_FLASH program, which start missions in the same window.
class Ftb2Frontend final : public Frontend {
public:
	[[nodiscard]] int run(const MenuOptions &options, overrides::Opened opened) const override;
};

}  // namespace socom::apps
