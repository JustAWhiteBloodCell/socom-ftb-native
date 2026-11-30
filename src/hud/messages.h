#pragma once

#include <span>
#include <string>
#include <vector>

#include "formats/movie.h"
#include "ui/still.h"

// What a mission says in lines at the bottom of the screen, docs/re/ui-hud.md.
namespace socom::hud {

struct Message {
	std::string text;
	float age = 0;  // seconds
	bool operator==(const Message &) const = default;
};

// One step later, and with more. Those that were seen long enough are gone.
void pass(std::vector<Message> &messages, float seconds, std::span<const std::string> more);

// The last one lowest.
[[nodiscard]] std::vector<ui::Draw> drawMessages(const formats::MovieLibrary &library, std::span<const Message> messages);

}  // namespace socom::hud
