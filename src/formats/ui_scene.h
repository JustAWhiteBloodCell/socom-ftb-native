#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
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
	// Where the line is across its node: starting there, centred on it, or ending there (Right is a guess, docs/re/ftb1.md).
	enum class Align : std::uint8_t { Left, Centre, Right } align = Align::Centre;
	std::uint32_t above = 15;  // texels from the node up to the top of the line
	std::uint32_t variable = 0;  // whose text it shows, by the variable's hash; 0 none
};

// What runs one of a button's scripts: a state that it comes into, or a button of the pad pressed on it, by the event's number.
struct UiSlot {
	bool state = false;
	std::uint32_t event = 0;
	std::uint32_t script = 0;  // by its name's hash; 0 none
	bool operator==(const UiSlot &) const = default;
};
inline constexpr std::uint32_t kHighlighted = 2;  // a state: the button is the one chosen
inline constexpr std::uint32_t kCrossEvent = 9;   // a button of the pad

// The state of a button that picks the colour of its words.
enum class UiButtonState : std::uint8_t { Normal, Highlighted, Disabled };

// A button: its own node (0 for one of the title's kind, which does not say), the node of its words, and its scripts. A button of a list
// also has its words' colour in each state, RGB 0 to 255; all zero where it has none, and its words keep their text's own colour.
struct UiButton {
	std::uint32_t node = 0;
	std::uint32_t words = 0;
	std::vector<UiSlot> slots;
	std::array<std::array<float, 3>, 3> colors{};
	// The script of an event, 0 if it has none.
	[[nodiscard]] std::uint32_t script(bool state, std::uint32_t event) const;
	// Its words' colour in a state, RGB 0 to 1; none if it has no colours.
	[[nodiscard]] std::optional<std::array<float, 3>> color(UiButtonState state) const;
};

// The buttons of the title's kind, in the entry's order.
[[nodiscard]] std::expected<std::vector<UiButton>, disc::Error> uiButtons(std::span<const std::byte> entry);

// A list of buttons that a menu moves through: its node, which holds theirs, and its buttons in their order.
struct UiMenu {
	std::uint32_t node = 0;
	std::vector<UiButton> buttons;
};

// Every list of buttons of the entry, in the entry's order. A list or a button that does not fit is an error.
[[nodiscard]] std::expected<std::vector<UiMenu>, disc::Error> uiMenus(std::span<const std::byte> entry);

// Every text record of the entry, in the entry's order. Their characters outside the entry, or longer than their room, are an error.
[[nodiscard]] std::expected<std::vector<UiText>, disc::Error> uiTexts(std::span<const std::byte> entry);

}  // namespace socom::formats
