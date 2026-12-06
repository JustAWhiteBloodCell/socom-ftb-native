#include "formats/font.h"

#include <bit>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

// Entry: begin and end of the list of fonts (offsets of each), two more words. Font: name; at C the table of codes, the number of
// buckets and of glyphs; at 28 the list of pages (begin, end, two words), each two texture hashes; spacing at 40 and scale at 4C.
constexpr std::size_t kList = 0, kFont = 0x50, kTable = 0x0C, kCodes = 0x10, kGlyphs = 0x14, kPages = 0x28, kPage = 8, kSpacing = 0x40,
					  kScale = 0x4C;
// The table of codes is buckets of a hash, the code modulo their number: each the first and last glyph of a chain, and a word. An
// empty one points at itself.
constexpr std::size_t kNode = 12;
// FontGlyph: the next of its chain first; the code at 8; its own color as four 16-bit numbers at 10, if bit 7 of 18 says so; its page
// at 18, bit 0; x and width at 2C, and at 30 the rows of its top and past its bottom.
constexpr std::size_t kGlyph = 0x40, kCode = 0x08, kColor = 0x10, kFlags = 0x18, kAcross = 0x2C, kRows = 0x30;
constexpr std::uint32_t kPageBit = 1, kOwnColor = 0x80;  // which of the page's two textures; a color of its own
// Far more buckets than glyphs that a font of a game has: a hostile number is refused before it is walked.
constexpr std::uint32_t kMostBuckets = 0x10000;

disc::Error corrupt(const std::string &what) { return {disc::ErrorCode::Corrupt, "font: " + what}; }

bool fits(std::span<const std::byte> entry, std::size_t at, std::size_t size) { return at <= entry.size() && size <= entry.size() - at; }

std::expected<Font, disc::Error> readFont(std::span<const std::byte> entry, std::size_t at) {
	if (!fits(entry, at, kFont)) {
		return std::unexpected(corrupt("a font outside the entry"));
	}
	Font font;
	font.name = le32(entry, at);
	font.spacing = le32(entry, at + kSpacing);
	font.scale = std::bit_cast<float>(le32(entry, at + kScale));
	const std::size_t pagesBegin = le32(entry, at + kPages), pagesEnd = le32(entry, at + kPages + 4);
	if (pagesBegin > pagesEnd || !fits(entry, pagesBegin, pagesEnd - pagesBegin) || (pagesEnd - pagesBegin) % kPage != 0) {
		return std::unexpected(corrupt("its pages"));
	}
	// Each font of the disc has one; which a glyph of a font of more would be on is not known.
	if (pagesEnd - pagesBegin != kPage) {
		return std::unexpected(corrupt(std::to_string((pagesEnd - pagesBegin) / kPage) + " pages, where only fonts of one are read"));
	}
	font.textures = {le32(entry, pagesBegin), le32(entry, pagesBegin + 4)};
	const std::size_t table = le32(entry, at + kTable);
	const std::uint32_t codes = le32(entry, at + kCodes), glyphs = le32(entry, at + kGlyphs);
	if (codes == 0 || codes > kMostBuckets || !fits(entry, table, codes * kNode) || glyphs > entry.size() / kGlyph) {
		return std::unexpected(corrupt("its table of codes"));
	}
	std::size_t budget = glyphs;
	for (std::uint32_t bucket = 0; bucket < codes; ++bucket) {
		const std::size_t node = table + bucket * kNode;
		for (std::size_t first = le32(entry, node); first != node; first = le32(entry, first)) {
			if (budget == 0) {
				return std::unexpected(corrupt("more glyphs than it says, or a chain that does not end"));
			}
			--budget;
			if (!fits(entry, first, kGlyph)) {
				return std::unexpected(corrupt("a glyph outside the entry"));
			}
			const auto code = static_cast<std::uint16_t>(le32(entry, first + kCode));
			if (code % codes != bucket) {
				return std::unexpected(corrupt("the glyph of code " + std::to_string(code) + " in another bucket"));
			}
			FontGlyph glyph;
			const std::uint32_t flags = le32(entry, first + kFlags);
			glyph.texture = static_cast<std::uint8_t>(flags & kPageBit);
			const std::uint32_t across = le32(entry, first + kAcross), rows = le32(entry, first + kRows);
			glyph.x = static_cast<std::uint16_t>(across & 0xFFFF);
			glyph.width = static_cast<std::uint16_t>(across >> 16);
			glyph.atTop = static_cast<std::int16_t>(rows & 0xFFFF);
			glyph.pastBottom = static_cast<std::int16_t>(rows >> 16);
			if (glyph.pastBottom > glyph.atTop || glyph.atTop > 0) {
				return std::unexpected(corrupt("the rows of code " + std::to_string(code)));
			}
			if ((flags & kOwnColor) != 0) {
				const std::uint32_t low = le32(entry, first + kColor), high = le32(entry, first + kColor + 4);
				glyph.color = std::array<std::uint8_t, 4>{static_cast<std::uint8_t>(low), static_cast<std::uint8_t>(low >> 16), static_cast<std::uint8_t>(high),
														   static_cast<std::uint8_t>(high >> 16)};
			}
			if (!font.glyphs.emplace(code, glyph).second) {
				return std::unexpected(corrupt("two glyphs of code " + std::to_string(code)));
			}
		}
	}
	if (font.glyphs.size() != glyphs) {
		return std::unexpected(corrupt(std::to_string(font.glyphs.size()) + " glyphs where it says " + std::to_string(glyphs)));
	}
	return font;
}

}  // namespace

std::expected<std::vector<Font>, disc::Error> readFonts(std::span<const std::byte> entry) {
	if (!fits(entry, kList, 8)) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t begin = le32(entry, kList), end = le32(entry, kList + 4);
	if (begin > end || !fits(entry, begin, end - begin) || (end - begin) % 4 != 0) {
		return std::unexpected(corrupt("its list of fonts"));
	}
	std::vector<Font> out;
	for (std::size_t item = begin; item < end; item += 4) {
		auto font = readFont(entry, le32(entry, item));
		if (!font) {
			return std::unexpected(font.error());
		}
		out.push_back(std::move(*font));
	}
	return out;
}

}  // namespace socom::formats
