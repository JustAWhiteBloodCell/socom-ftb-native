#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

#include "platform/bindings.h"

namespace socom::apps {

// What a key, a button or the mouse is in the menus, of ui::Pressed. The mouse has no pointer there, as the menus have none.
[[nodiscard]] std::uint32_t menuButtons(const SDL_Event &event);
// The same for what is let go.
[[nodiscard]] std::uint32_t menuReleased(const SDL_Event &event);
// What is for the program and not for the menus.
enum class MenuCommand { None, Quit, Restart, Look, Help };
[[nodiscard]] MenuCommand menuCommand(const SDL_Event &event);

// Lines that tell of all of a device. From the same tables.
[[nodiscard]] std::vector<std::string> menuHelp(platform::Device device);

}  // namespace socom::apps
