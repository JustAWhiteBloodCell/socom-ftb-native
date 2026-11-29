#include "formats/actions.h"

#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kList = 0x14;
constexpr std::size_t kRecord = 100;
constexpr std::uint32_t kStartsHidden = 1u << 27;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "actions: " + what}; }

}  // namespace

std::expected<std::set<std::uint32_t>, Error> parseHiddenAtStart(std::span<const std::byte> entry) {
	if (entry.size() < kList) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t end = le32(entry, 4);
	if (le32(entry, 0) != kList || le32(entry, 8) != end || end < kList || end > entry.size() || (end - kList) % 4 != 0) {
		return std::unexpected(corrupt("list"));
	}
	const std::size_t count = (end - kList) / 4;
	if ((entry.size() - end) % kRecord != 0 || (entry.size() - end) / kRecord != count) {
		return std::unexpected(corrupt("record count"));
	}
	std::set<std::uint32_t> hidden;
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t record = end + kRecord * i;
		if (le32(entry, kList + 4 * i) != record) {
			return std::unexpected(corrupt("record position"));
		}
		const std::uint32_t first = le32(entry, record + 8), other = le32(entry, record + 0x10);
		if (first != 0 && (le32(entry, record + 0x58) & kStartsHidden) != 0) {
			hidden.insert(first);
		}
		// What takes the first one's place later.
		if (other != 0 && other != first) {
			hidden.insert(other);
		}
	}
	return hidden;
}

}  // namespace socom::formats
