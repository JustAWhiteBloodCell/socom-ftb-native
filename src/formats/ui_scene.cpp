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
// word that ends a list). Then the node at 8; at 20 its characters, their room and length; the font at 30, the size at 48 and the
// color at 60.
constexpr std::array<std::uint32_t, 2> kTextKinds{0x5C6A450F, 0x5E6A383A};  // the second a button's
constexpr std::uint32_t kLinked = 0xEEC2DA6D, kListEnd = 0x8D288C;
constexpr std::size_t kText = 0xE0, kNode = 0x08, kList = 0x0C, kChars = 0x20, kRoom = 0x24, kLength = 0x28, kFont = 0x30, kSize = 0x48, kColor = 0x60;

// A button of the title's kind: its kind, a word, and an empty list at C; its slots' begin and end at 28, each slot 50 bytes with the
// script at 4. Its words are the text record between its head and its slots.
constexpr std::uint32_t kButtonKind = 0xFAD226AE;
constexpr std::size_t kButton = 0x30, kSlots = 0x28, kSlotScript = 4;

bool listAt(std::span<const std::byte> entry, std::size_t at) {
	return le32(entry, at) == at && le32(entry, at + 4) == at && le32(entry, at + 8) == 0x8D288C;
}

disc::Error error(disc::ErrorCode code, const std::string &what) { return {code, "the UI entry of a scene: " + what}; }

std::expected<std::vector<std::pair<std::size_t, UiText>>, disc::Error> uiTextPlaces(std::span<const std::byte> entry) {
	std::vector<std::pair<std::size_t, UiText>> out;
	for (std::size_t at = 0; entry.size() >= kText && at <= entry.size() - kText; at += 4) {
		if (std::ranges::find(kTextKinds, le32(entry, at)) == kTextKinds.end() || le32(entry, at + 4) != kLinked || !listAt(entry, at + kList)) {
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
		if (begin < at || begin > end || end > entry.size() || (end - begin) % kSlot != 0) {
			return std::unexpected(error(disc::ErrorCode::Corrupt, "the slots of a button"));
		}
		UiButton button;
		for (std::size_t slot = begin; slot < end; slot += kSlot) {
			button.slots.push_back(le32(entry, slot + kSlotScript));
		}
		for (const auto &[place, text] : *texts) {
			if (place > at && place < begin) {
				button.words = text.node;
			}
		}
		out.push_back(std::move(button));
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
