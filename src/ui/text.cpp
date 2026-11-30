#include "ui/text.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace socom::ui {

namespace {

constexpr float kPixel = 20;
constexpr float kMargin = 40;      // at the right of every box
constexpr float kWrapMargin = 100;  // and more where lines are broken
constexpr float kScalable = 1024;
constexpr std::uint32_t kDollar = '$', kSpace = ' ', kBroken = 0xFFFD;

float onPixel(float value) { return std::round(value / kPixel) * kPixel; }

// Takes one character off the front. Bytes that are not UTF-8 become a character that no font has, one at a time.
std::uint32_t next(std::string_view &text) {
	const auto byte = [&](std::size_t i) { return static_cast<std::uint32_t>(static_cast<unsigned char>(text[i])); };
	const std::uint32_t first = byte(0);
	const std::size_t size = first < 0x80 ? 1 : first >> 5 == 6 ? 2 : first >> 4 == 14 ? 3 : first >> 3 == 30 ? 4 : 0;
	if (size == 0 || size > text.size()) {
		text.remove_prefix(1);
		return kBroken;
	}
	std::uint32_t value = size == 1 ? first : first & (0xFFu >> (size + 1));
	for (std::size_t i = 1; i < size; ++i) {
		if (byte(i) >> 6 != 2) {
			text.remove_prefix(1);
			return kBroken;
		}
		value = value << 6 | (byte(i) & 63);
	}
	text.remove_prefix(size);
	return value;
}

// Something that takes room on a line: a glyph or a picture.
struct Item {
	std::size_t glyph = 0;
	std::string picture{};  // if not empty
	float width = 0;
	bool space = false;
	bool ends = false;  // a line mark, with nothing to show
};

float advanceOf(const formats::MovieFont &font, std::uint32_t code, float scale) {
	const auto glyph = std::ranges::lower_bound(font.glyphs, code, {}, &formats::Glyph::code);
	// The game's advances are whole units.
	return glyph == font.glyphs.end() || glyph->code != code ? 0 : std::trunc(static_cast<float>(glyph->advance) * scale);
}

std::vector<Item> itemsOf(const formats::MovieFont &font, std::string_view text, float scale,
						  const PictureWidth &pictures) {
	std::vector<Item> out;
	while (!text.empty()) {
		if (text.starts_with("#N")) {
			text.remove_prefix(2);
			out.push_back({.ends = true});
			continue;
		}
		if (text.front() == '{') {
			if (const std::size_t close = text.find('}'); close != std::string_view::npos) {
				const std::string_view name = text.substr(1, close - 1);
				if (const auto width = pictures(name)) {
					out.push_back({.picture = std::string(name), .width = *width});
				}
				text.remove_prefix(close + 1);
				continue;
			}
		}
		const std::uint32_t code = next(text);
		const auto glyph = std::ranges::lower_bound(font.glyphs, code, {}, &formats::Glyph::code);
		if (code == kDollar || glyph == font.glyphs.end() || glyph->code != code) {
			continue;
		}
		out.push_back({.glyph = static_cast<std::size_t>(glyph - font.glyphs.begin()),
					   .width = advanceOf(font, code, scale),
					   .space = code == kSpace});
	}
	return out;
}

// Where each line ends, in items.
std::vector<std::size_t> linesOf(const std::vector<Item> &items, bool wraps, float room, float space) {
	std::vector<std::size_t> ends;
	float width = 0;
	std::size_t start = 0;  // of the line
	for (std::size_t i = 0; i < items.size();) {
		if (items[i].ends) {
			ends.push_back(++i);
			start = i;
			width = 0;
			continue;
		}
		// A word, or one space.
		std::size_t end = i;
		float word = 0;
		do {
			word += items[end].width;
			++end;
		} while (!items[i].space && end < items.size() && !items[end].space && !items[end].ends);
		if (wraps && !items[i].space && i > start && width + word > room) {
			ends.push_back(i);
			start = i;
			// The game counts the space that the line was broken at.
			width = space;
		}
		width += word;
		i = end;
	}
	ends.push_back(items.size());
	return ends;
}

}  // namespace

Laid layOut(const formats::MovieFont &font, const formats::TextField &field, std::string_view text, const PictureWidth &pictures, const std::optional<Lines> &only) {
	Laid out;
	out.scale = font.size == 0 ? static_cast<float>(field.size) / kScalable : 1;
	const auto items = itemsOf(font, text, out.scale, pictures);
	const float left = field.box[0];
	const float room = static_cast<float>(field.box[2]) - kMargin - left;
	const float space = advanceOf(font, kSpace, out.scale);
	const auto ends = linesOf(items, field.wraps, room - kWrapMargin, space);
	out.lines = ends.size();
	std::size_t i = 0;
	for (std::size_t line = 0; line < ends.size(); ++line) {
		float width = 0;
		for (std::size_t k = i; k < ends[line]; ++k) {
			width += items[k].width;
		}
		// The space that a line was broken at counts in the next one, though it is drawn in neither.
		if (line + 1 < ends.size() && ends[line] > i && items[ends[line] - 1].space) {
			width -= items[ends[line] - 1].width;
		}
		if (line > 0 && i > 0 && !items[i - 1].ends) {
			width += space;
		}
		float pen = left;
		if (field.align == formats::Align::Right) {
			pen = left + room - width;
		} else if (field.align == formats::Align::Middle) {
			pen = left + (room - width) / 2;
		}
		if (font.size != 0) {
			pen = onPixel(pen);
		}
		const bool shown = !only || (line >= only->first && line - only->first < only->count);
		const std::size_t row = only && shown ? line - only->first : line;
		for (; i < ends[line]; ++i) {
			const Item &item = items[i];
			if (!shown) {
				continue;
			}
			if (!item.picture.empty()) {
				out.pictures.push_back({item.picture, pen, row});
			} else if (!item.ends) {
				out.glyphs.push_back({item.glyph, pen, static_cast<float>(row) * static_cast<float>(field.size)});
			}
			pen += item.width;
		}
	}
	return out;
}

}  // namespace socom::ui
