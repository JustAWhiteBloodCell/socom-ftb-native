#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "disc/disc.h"

// The UI__ entry of one of Fireteam Bravo 1's scenes of menus (docs/re/ftb1.md, the front end).
namespace socom::formats {

// The scripts that opening a dialog runs, by their names' hashes, in order: the slots of the dialog's own list, which is named by
// the dialog's name (dlgMenu.rdr). A dialog that is not there, or a list that does not fit, is an error.
[[nodiscard]] std::expected<std::vector<std::uint32_t>, disc::Error> dialogScripts(std::span<const std::byte> entry, std::string_view dialog);

// A text that the scene shows at a node of its level.
struct UiText {
	std::uint32_t node = 0;  // by its hash
	std::string chars;       // each byte a code of the font; empty for one that the program fills in
	std::uint32_t font = 0;  // by its name
	float size = 0;          // times the font's scale: units of the scene for a texel
	std::array<float, 4> color{};  // RGBA, 0 to 1
	bool button = false;           // a button's words: of the kind that the chosen button's are
};

// A button of the title's kind: the node of its words, which its record holds, and the script that each event runs, by the event's
// number (0 none). Event 0 runs when it opens, 1 when cross is pressed on it, 7 triangle.
struct UiButton {
	std::uint32_t words = 0;
	std::vector<std::uint32_t> slots;
};

[[nodiscard]] std::expected<std::vector<UiButton>, disc::Error> uiButtons(std::span<const std::byte> entry);

// Every text record of the entry, in the entry's order. Their characters outside the entry, or longer than their room, are an error.
[[nodiscard]] std::expected<std::vector<UiText>, disc::Error> uiTexts(std::span<const std::byte> entry);

}  // namespace socom::formats
