#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "formats/movie.h"
#include "ui/still.h"

// What a mission says in boxes at the top and the bottom of the screen, docs/re/ui-hud.md.
namespace socom::hud {

struct Message {
	std::string text;
	float age = 0;      // seconds
	float seconds = 5;  // that it is seen, before it fades
	bool top = false;   // where what is said is
	bool operator==(const Message &) const = default;
};

// A text with $1v and so on in it, which stand for the first of some numbers and so on. docs/re/story.md
[[nodiscard]] std::string withNumbers(std::string_view text, std::span<const std::uint32_t> numbers);

// One step later, and with more. Those that were seen long enough are gone.
void pass(std::vector<Message> &messages, float seconds, std::span<const Message> more);

// The boxes and what is in them, the last one lowest.
[[nodiscard]] std::vector<ui::Draw> drawMessages(const formats::MovieLibrary &library, std::span<const Message> messages);

// How far that is, as the binoculars tell it.
[[nodiscard]] std::string inMetres(float away);

// The whole screen, by how white it is before the player's eyes.
[[nodiscard]] ui::Draw drawWhite(float share);

// A square of where a grenade would fly, at a pixel and so far from the eye. along: 0 to 1 of its way; the last one is full and red.
[[nodiscard]] ui::Draw drawStep(float x, float y, float away, float along, bool last);

// What is marked in the picture, at a pixel: its name over it, and how far away it is, in units of the level, under it.
[[nodiscard]] std::vector<ui::Draw> drawMark(const formats::MovieLibrary &library, std::string_view name, float away, float x, float y);

}  // namespace socom::hud
