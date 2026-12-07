#include "formats/ui_scene.h"

#include <algorithm>
#include <bit>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

// The dialog's name follows the begin and end of its list of slots and two words; each slot is 50 bytes, a 1 and the
// hash of a script first.
constexpr std::size_t kBefore = 0x10, kSlot = 0x50;
constexpr std::uint32_t kScript = 1;

// A text record is found by its head: its kind, a word of all linked records, and an empty list (pointing at itself twice, and the
// word that ends a list). Then the node at 8; at 20 its characters, their room and length; the font at 30, the size at 48, the
// color at 60; at 94 a byte whose two low bits say how the line is aligned across, and bit 4 how high it stands: its top 15 texels above
// the node if set, else 25. The other bits are not known. With 0086A970 at C0, the word at C4 is a variable whose text the line shows.
constexpr std::array<std::uint32_t, 2> kTextKinds{0x5C6A450F, 0x5E6A383A};  // the second a button's
constexpr std::uint32_t kLinked = 0xEEC2DA6D, kListEnd = 0x8D288C;
constexpr std::size_t kText = 0xE0, kNode = 0x08, kList = 0x0C, kChars = 0x20, kRoom = 0x24, kLength = 0x28, kFont = 0x30, kSize = 0x48, kColor = 0x60,
					  kAlign = 0x94;
constexpr std::uint8_t kHigh = 0x10;
constexpr std::uint32_t kShowsVariable = 0x0086A970;
constexpr std::size_t kMark = 0xC0, kVariable = 0xC4;

// A button of the title's kind: its kind, a word, and an empty list at C; its slots' begin and end at 28. Its words are the text
// record between its head and its slots.
constexpr std::uint32_t kButtonKind = 0xFAD226AE;
constexpr std::size_t kButton = 0x30, kSlots = 0x28;
// A slot of a button's scripts, 50 bytes: 1 for a state and 0 for a button of the pad, the script at 4, the event at 4C.
constexpr std::size_t kSlotScript = 4, kSlotEvent = 0x4C;
// A list of buttons: its kind, a word, and an empty list at C; at 20 a record whose words 4 and 8 are the begin and end of the places
// of its buttons; its node at 24. Each button: its words' text record at 20, its node at 100, the colours of its words at 1E8 (three
// RGB floats 0 to 255 each for normal, highlighted and disabled), its slots' begin and end at 210.
constexpr std::uint32_t kMenuKind = 0xF20E10B8;
constexpr std::size_t kMenu = 0x28, kMenuButtons = 0x20, kMenuNode = 0x24, kButtonsBegin = 4, kMenuButton = 0x218, kButtonText = 0x20,
					  kButtonNode = 0x100, kButtonColors = 0x1E8, kButtonSlots = 0x210;
constexpr float kMostColor = 255;

bool fits(std::span<const std::byte> entry, std::size_t at, std::size_t size) { return at <= entry.size() && size <= entry.size() - at; }

bool listAt(std::span<const std::byte> entry, std::size_t at) {
	return le32(entry, at) == at && le32(entry, at + 4) == at && le32(entry, at + 8) == 0x8D288C;
}

disc::Error error(disc::ErrorCode code, const std::string &what) { return {code, "the UI entry of a scene: " + what}; }

bool textAt(std::span<const std::byte> entry, std::size_t at) {
	return fits(entry, at, kText) && std::ranges::find(kTextKinds, le32(entry, at)) != kTextKinds.end() && le32(entry, at + 4) == kLinked &&
		   listAt(entry, at + kList);
}

// The slots between begin and end, which must be whole and inside the entry.
std::expected<std::vector<UiSlot>, disc::Error> slotsOf(std::span<const std::byte> entry, std::size_t begin, std::size_t end) {
	if (begin > end || end > entry.size() || (end - begin) % kSlot != 0) {
		return std::unexpected(error(disc::ErrorCode::Corrupt, "the slots of a button"));
	}
	std::vector<UiSlot> out;
	for (std::size_t slot = begin; slot < end; slot += kSlot) {
		out.push_back({le32(entry, slot) == 1, le32(entry, slot + kSlotEvent), le32(entry, slot + kSlotScript)});
	}
	return out;
}

std::expected<std::vector<std::pair<std::size_t, UiText>>, disc::Error> uiTextPlaces(std::span<const std::byte> entry) {
	std::vector<std::pair<std::size_t, UiText>> out;
	for (std::size_t at = 0; entry.size() >= kText && at <= entry.size() - kText; at += 4) {
		if (!textAt(entry, at)) {
			continue;
		}
		UiText text;
		text.node = le32(entry, at + kNode);
		text.button = le32(entry, at) == kTextKinds[1];
		const std::size_t chars = le32(entry, at + kChars), room = le32(entry, at + kRoom), length = le32(entry, at + kLength);
		if (length > room || (length != 0 && (chars > entry.size() || length > entry.size() - chars))) {
			return std::unexpected(error(disc::ErrorCode::Corrupt, "the characters of a text"));
		}
		for (std::size_t i = 0; i < length; ++i) {
			text.chars.push_back(static_cast<char>(entry[chars + i]));
		}
		switch (std::to_integer<std::uint8_t>(entry[at + kAlign]) & 3) {
		case 0:
			text.align = UiText::Align::Left;
			break;
		case 1:
			text.align = UiText::Align::Centre;
			break;
		case 2:
			text.align = UiText::Align::Right;
			break;
		default:
			return std::unexpected(error(disc::ErrorCode::Corrupt, "a text's alignment"));
		}
		text.above = (std::to_integer<std::uint8_t>(entry[at + kAlign]) & kHigh) != 0 ? 15 : 25;
		text.variable = le32(entry, at + kMark) == kShowsVariable ? le32(entry, at + kVariable) : 0;
		text.font = le32(entry, at + kFont);
		text.size = std::bit_cast<float>(le32(entry, at + kSize));
		for (std::size_t i = 0; i < text.color.size(); ++i) {
			text.color[i] = std::bit_cast<float>(le32(entry, at + kColor + 4 * i));
		}
		out.emplace_back(at, std::move(text));
	}
	return out;
}

}  // namespace

std::expected<std::vector<std::uint32_t>, disc::Error> dialogScripts(std::span<const std::byte> entry, std::string_view dialog) {
	if (dialog.empty()) {
		return std::unexpected(error(disc::ErrorCode::Corrupt, "a dialog without a name"));
	}
	std::vector<std::byte> name;
	for (const char c : dialog) {
		name.push_back(static_cast<std::byte>(c));
	}
	name.push_back(std::byte{0});
	// The name stands at a word, after its list.
	for (auto at = std::ranges::search(entry, name).begin(); at != entry.end(); at = std::ranges::search(std::span(at + 1, entry.end()), name).begin()) {
		const auto place = static_cast<std::size_t>(at - entry.begin());
		if (place % 4 != 0 || place < kBefore) {
			continue;
		}
		const std::size_t begin = le32(entry, place - kBefore), end = le32(entry, place - kBefore + 4);
		if (begin > end || end > entry.size() || (end - begin) % kSlot != 0) {
			return std::unexpected(error(disc::ErrorCode::Corrupt, std::string(dialog) + ": its list of scripts"));
		}
		std::vector<std::uint32_t> out;
		for (std::size_t slot = begin; slot < end; slot += kSlot) {
			if (le32(entry, slot) == kScript && le32(entry, slot + 4) != 0) {
				out.push_back(le32(entry, slot + 4));
			}
		}
		return out;
	}
	return std::unexpected(error(disc::ErrorCode::Corrupt, "no dialog " + std::string(dialog)));
}

std::expected<std::vector<UiButton>, disc::Error> uiButtons(std::span<const std::byte> entry) {
	const auto texts = uiTextPlaces(entry);
	if (!texts) {
		return std::unexpected(texts.error());
	}
	std::vector<UiButton> out;
	for (std::size_t at = 0; entry.size() >= kButton && at <= entry.size() - kButton; at += 4) {
		if (le32(entry, at) != kButtonKind || !listAt(entry, at + kList)) {
			continue;
		}
		const std::size_t begin = le32(entry, at + kSlots), end = le32(entry, at + kSlots + 4);
		auto slots = begin < at ? std::unexpected(error(disc::ErrorCode::Corrupt, "the slots of a button before it")) : slotsOf(entry, begin, end);
		if (!slots) {
			return std::unexpected(slots.error());
		}
		UiButton button;
		button.slots = std::move(*slots);
		for (const auto &[place, text] : *texts) {
			if (place > at && place < begin) {
				button.words = text.node;
			}
		}
		out.push_back(std::move(button));
	}
	return out;
}

std::uint32_t UiButton::script(bool state, std::uint32_t event) const {
	const auto found = std::ranges::find_if(slots, [&](const UiSlot &slot) { return slot.state == state && slot.event == event; });
	return found == slots.end() ? 0 : found->script;
}

std::optional<std::array<float, 3>> UiButton::color(UiButtonState state) const {
	if (std::ranges::all_of(colors, [](const std::array<float, 3> &rgb) { return rgb == std::array<float, 3>{}; })) {
		return std::nullopt;
	}
	std::array<float, 3> out = colors[static_cast<std::size_t>(state)];
	for (float &c : out) {
		c /= kMostColor;
	}
	return out;
}

std::expected<std::vector<UiMenu>, disc::Error> uiMenus(std::span<const std::byte> entry) {
	std::vector<UiMenu> out;
	for (std::size_t at = 0; entry.size() >= kMenu && at <= entry.size() - kMenu; at += 4) {
		if (le32(entry, at) != kMenuKind || le32(entry, at + 4) != kLinked || !listAt(entry, at + kList)) {
			continue;
		}
		const std::size_t list = le32(entry, at + kMenuButtons);
		if (!fits(entry, list, kButtonsBegin + 8)) {
			return std::unexpected(error(disc::ErrorCode::Corrupt, "the buttons of a list"));
		}
		const std::size_t begin = le32(entry, list + kButtonsBegin), end = le32(entry, list + kButtonsBegin + 4);
		if (begin > end || end > entry.size() || (end - begin) % 4 != 0) {
			return std::unexpected(error(disc::ErrorCode::Corrupt, "the buttons of a list"));
		}
		UiMenu menu;
		menu.node = le32(entry, at + kMenuNode);
		for (std::size_t place = begin; place < end; place += 4) {
			const std::size_t record = le32(entry, place);
			if (!fits(entry, record, kMenuButton) || !textAt(entry, record + kButtonText)) {
				return std::unexpected(error(disc::ErrorCode::Corrupt, "a button of a list, or its words"));
			}
			auto slots = slotsOf(entry, le32(entry, record + kButtonSlots), le32(entry, record + kButtonSlots + 4));
			if (!slots) {
				return std::unexpected(slots.error());
			}
			UiButton button{le32(entry, record + kButtonNode), le32(entry, record + kButtonText + kNode), std::move(*slots), {}};
			for (std::size_t i = 0; i < 9; ++i) {
				const float c = std::bit_cast<float>(le32(entry, record + kButtonColors + 4 * i));
				if (!(c >= 0 && c <= kMostColor)) {
					return std::unexpected(error(disc::ErrorCode::Corrupt, "the colours of a button's words"));
				}
				button.colors[i / 3][i % 3] = c;
			}
			menu.buttons.push_back(std::move(button));
		}
		out.push_back(std::move(menu));
	}
	return out;
}

std::expected<std::vector<UiText>, disc::Error> uiTexts(std::span<const std::byte> entry) {
	auto placed = uiTextPlaces(entry);
	if (!placed) {
		return std::unexpected(placed.error());
	}
	std::vector<UiText> out;
	for (auto &[place, text] : *placed) {
		out.push_back(std::move(text));
	}
	return out;
}

}  // namespace socom::formats
