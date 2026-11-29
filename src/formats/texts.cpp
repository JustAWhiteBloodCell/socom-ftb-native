#include "formats/texts.h"

#include <algorithm>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x90;
constexpr std::size_t kRow = 8;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "texts: " + what}; }

}  // namespace

std::expected<Texts, Error> Texts::parse(std::span<const std::byte> entry) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t size = le32(entry, 0x20), table = le32(entry, 0x28), end = le32(entry, 0x2C), rows = le32(entry, 0x34);
	if (end != entry.size() || table < kHeader || table > end || size > table - kHeader || rows != end - table || rows % kRow != 0) {
		return std::unexpected(corrupt("layout"));
	}
	Texts out;
	out.bytes_.reserve(size);
	for (const std::byte b : entry.subspan(kHeader, size)) {
		out.bytes_.push_back(static_cast<char>(b));
	}
	if (rows != 0 && (size == 0 || out.bytes_.back() != 0)) {
		return std::unexpected(corrupt("last text has no end"));
	}
	out.rows_.reserve(rows / kRow);
	for (std::size_t at = table; at < end; at += kRow) {
		const Row row{le32(entry, at), le32(entry, at + 4)};
		if (row.offset < kHeader || row.offset - kHeader >= size) {
			return std::unexpected(corrupt("text outside its region"));
		}
		if (!out.rows_.empty() && row.hash <= out.rows_.back().hash) {
			return std::unexpected(corrupt("order"));
		}
		out.rows_.push_back({row.hash, row.offset - kHeader});
	}
	return out;
}

std::optional<std::string_view> Texts::find(std::uint32_t hash) const {
	const auto row = std::ranges::lower_bound(rows_, hash, {}, &Row::hash);
	if (row == rows_.end() || row->hash != hash) {
		return std::nullopt;
	}
	return std::string_view(bytes_.data() + row->offset);
}

}  // namespace socom::formats
