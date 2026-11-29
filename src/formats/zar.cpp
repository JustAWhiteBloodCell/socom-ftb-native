#include "formats/zar.h"

#include <algorithm>
#include <array>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::uint64_t kHeaderSize = 0x64;
constexpr std::uint64_t kEntrySize = 16;
constexpr std::uint32_t kAlign = 0x800;
constexpr std::uint32_t kVersion = 0x20002;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "ZAR: " + what}; }
Error unsupported(const std::string &what) { return Error{ErrorCode::Unsupported, "ZAR: " + what}; }

}  // namespace

std::expected<Zar, Error> Zar::open(Source &source) {
	if (source.size() < kHeaderSize) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	std::array<std::byte, kHeaderSize> header;
	if (auto done = source.read(0, header); !done) {
		return std::unexpected(done.error());
	}
	// There is no magic number. These three words are the same in every known file.
	if (le32(header, 0x00) != 0 || le32(header, 0x10) != kAlign || le32(header, 0x60) != kVersion) {
		return std::unexpected(unsupported("not a known header"));
	}
	const std::uint64_t count = le32(header, 0x04);
	const std::uint64_t textSize = le32(header, 0x08);
	const std::uint32_t textAddress = le32(header, 0x0C);
	const std::uint64_t room = source.size() - kHeaderSize;
	if (count == 0 || textSize > room || count > (room - textSize) / kEntrySize) {
		return std::unexpected(corrupt("table does not fit"));
	}
	std::vector<std::byte> raw(static_cast<std::size_t>(textSize + count * kEntrySize));
	if (auto done = source.read(kHeaderSize, raw); !done) {
		return std::unexpected(done.error());
	}
	const auto all = std::span<const std::byte>(raw);
	const auto text = all.first(static_cast<std::size_t>(textSize));
	const auto table = all.subspan(text.size());
	const std::uint64_t dataStart = (kHeaderSize + raw.size() + kAlign - 1) / kAlign * kAlign;

	if (le32(table, 12) != count - 1) {
		return std::unexpected(unsupported("nested entries"));
	}
	Zar zar;
	zar.entries_.reserve(static_cast<std::size_t>(count - 1));
	for (std::size_t at = kEntrySize; at < table.size(); at += kEntrySize) {
		if (le32(table, at + 12) != 0) {
			return std::unexpected(unsupported("nested entries"));
		}
		// The address is only meaningful relative to the table's. Wrapping makes one below it huge.
		const std::uint32_t nameAt = le32(table, at) - textAddress;
		if (nameAt >= text.size()) {
			return std::unexpected(corrupt("name outside the strings"));
		}
		const auto tail = text.subspan(nameAt);
		const auto end = std::ranges::find(tail, std::byte{0});
		if (end == tail.begin() || end == tail.end()) {
			return std::unexpected(corrupt("entry name"));
		}
		ZarEntry entry;
		std::ranges::transform(tail.begin(), end, std::back_inserter(entry.name),
							   [](std::byte b) { return std::to_integer<char>(b); });
		entry.offset = dataStart + le32(table, at + 4);
		entry.size = le32(table, at + 8);
		if (entry.offset > source.size() || entry.size > source.size() - entry.offset) {
			return std::unexpected(corrupt("entry outside the file: " + entry.name));
		}
		zar.entries_.push_back(std::move(entry));
	}
	return zar;
}

}  // namespace socom::formats
