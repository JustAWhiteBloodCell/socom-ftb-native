#include "formats/parts.h"

#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kScroll = 24;
constexpr std::size_t kScrollTail = 64;  // zeros after the last one

constexpr std::size_t kPartHeader = 0x44;
constexpr std::size_t kMaxParts = 64;  // Discs have up to 4.

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "parts: " + what}; }

// The table is the words in [first, last). Its objects lie in [low, high).
std::expected<std::vector<ObjectRange>, Error> readTable(std::span<const std::byte> entry, std::size_t first,
														  std::size_t last, std::size_t low, std::size_t high) {
	if ((last - first) % 4 != 0) {
		return std::unexpected(corrupt("object table size"));
	}
	std::vector<ObjectRange> objects;
	objects.reserve((last - first) / 4);
	for (std::size_t at = first; at < last; at += 4) {
		const std::size_t offset = le32(entry, at);
		if (offset % 16 != 0 || offset < low || offset >= high || high - offset < 4) {
			return std::unexpected(corrupt("object outside its region"));
		}
		if (!objects.empty()) {
			if (offset <= objects.back().offset) {
				return std::unexpected(corrupt("object table order"));
			}
			objects.back().size = offset - objects.back().offset;
		}
		objects.push_back({offset, high - offset});
	}
	return objects;
}

// end must not be past the entry. Nothing if the table is not of the known layout: what it has in common on both discs is not known.
std::vector<Scroll> readScrolls(std::span<const std::byte> entry, std::size_t begin, std::size_t end) {
	std::vector<Scroll> out;
	std::size_t at = begin;
	for (; at + kScroll + kScrollTail <= end; at += kScroll) {
		const Scroll scroll{le32(entry, at), le32(entry, at + 4) & 0xFFFF,
							{std::bit_cast<float>(le32(entry, at + 8)), std::bit_cast<float>(le32(entry, at + 12))}};
		if (le32(entry, at + 16) != 0xFFFFFFFF || le32(entry, at + 20) != 0 || !std::isfinite(scroll.speed[0]) || !std::isfinite(scroll.speed[1])) {
			return {};
		}
		out.push_back(scroll);
	}
	// Whole records and the tail, and nothing else.
	return at + kScrollTail == end ? out : std::vector<Scroll>{};
}

std::expected<Part, Error> readPart(std::span<const std::byte> entry, std::size_t begin, std::size_t end) {
	if (end - begin < kPartHeader) {
		return std::unexpected(corrupt("part shorter than its header"));
	}
	const auto word = [&](std::size_t at) -> std::size_t { return le32(entry, begin + at); };
	const std::size_t firstTable = word(0x28), firstEnd = word(0x2C), firstData = word(0x30);
	const std::size_t secondTable = word(0x18), secondEnd = word(0x1C), secondData = word(0x20);
	const std::size_t thirdTable = word(0x38), thirdEnd = word(0x3C), thirdData = word(0x40);
	if (begin > thirdTable || thirdTable > thirdEnd || thirdEnd > thirdData || thirdData > firstTable || firstTable > firstEnd || firstEnd > firstData || firstData > secondTable ||
		secondTable > secondEnd || secondEnd > secondData || secondData > end) {
		return std::unexpected(corrupt("object tables out of order"));
	}
	auto textures = readTable(entry, thirdTable, thirdEnd, thirdData, firstTable);
	if (!textures) {
		return std::unexpected(textures.error());
	}
	auto meshes = readTable(entry, firstTable, firstEnd, firstData, secondTable);
	if (!meshes) {
		return std::unexpected(meshes.error());
	}
	auto secondary = readTable(entry, secondTable, secondEnd, secondData, end);
	if (!secondary) {
		return std::unexpected(secondary.error());
	}
	return Part{le32(entry, begin), le32(entry, begin + 4), std::move(*textures), std::move(*meshes), std::move(*secondary),
				readScrolls(entry, begin + word(0x34), secondTable)};
}

}  // namespace

std::expected<std::vector<Part>, Error> parseParts(std::span<const std::byte> entry) {
	if (entry.size() < 8) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t count = le32(entry, 0);
	if (le32(entry, 4) != entry.size()) {
		return std::unexpected(corrupt("entry size"));
	}
	if (count > kMaxParts || count > (entry.size() - 8) / 4) {
		return std::unexpected(corrupt("part count"));
	}
	std::vector<Part> parts;
	parts.reserve(count);
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t begin = le32(entry, 8 + 4 * i);
		const std::size_t end = i + 1 < count ? le32(entry, 8 + 4 * (i + 1)) : entry.size();
		if ((i == 0 && begin != 8 + 4 * count) || begin >= end || end > entry.size()) {
			return std::unexpected(corrupt("part offsets"));
		}
		auto part = readPart(entry, begin, end);
		if (!part) {
			return std::unexpected(part.error());
		}
		parts.push_back(std::move(*part));
	}
	return parts;
}

}  // namespace socom::formats
