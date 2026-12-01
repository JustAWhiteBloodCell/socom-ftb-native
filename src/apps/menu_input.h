#pragma once

#include <cstdint>
#include <span>

#include "platform/bindings.h"

namespace socom::apps {

// What actions of Scheme::Menus are in the menus, of ui::Pressed. The mouse has no pointer there, as the menus have none.
[[nodiscard]] std::uint32_t menuButtons(std::span<const platform::Action> actions);
// The same of what is held.
[[nodiscard]] std::uint32_t menuHeld(const platform::Layout &layout, const platform::Held &held);

}  // namespace socom::apps
