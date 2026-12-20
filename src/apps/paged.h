#pragma once

#include "hud/hud.h"

namespace socom::apps {

// A HUD with pages over the mission, such as the map. While one other than playing is on the screen, the mission waits.
class Paged {
public:
	virtual ~Paged() = default;
	[[nodiscard]] virtual hud::Page page() const = 0;
	[[nodiscard]] virtual bool offers(hud::Page page) const = 0;
	virtual void show(hud::Page page) = 0;
	virtual void close() = 0;
	// Of a page, once: whether it is over.
	[[nodiscard]] virtual bool takeClosed() = 0;
};

}  // namespace socom::apps
