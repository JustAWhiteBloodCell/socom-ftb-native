#include "formats/actions.h"

#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kList = 0x14;
constexpr std::size_t kRecord = 100;
constexpr std::uint32_t kStartsHidden = 1u << 27;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "actions: " + what}; }

// Places of the records.
std::expected<std::vector<std::size_t>, Error> records(std::span<const std::byte> entry) {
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
	std::vector<std::size_t> out;
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t record = end + kRecord * i;
		if (le32(entry, kList + 4 * i) != record) {
			return std::unexpected(corrupt("record position"));
		}
		out.push_back(record);
	}
	return out;
}

}  // namespace

std::expected<std::set<std::uint32_t>, Error> parseHiddenAtStart(std::span<const std::byte> entry) {
	const auto all = records(entry);
	if (!all) {
		return std::unexpected(all.error());
	}
	std::set<std::uint32_t> hidden;
	for (const std::size_t record : *all) {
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

constexpr std::uint32_t kSatchel = 0x40000;

std::expected<std::vector<Usable>, Error> parseUsables(std::span<const std::byte> entry) {
	const auto all = records(entry);
	if (!all) {
		return std::unexpected(all.error());
	}
	std::vector<Usable> out;
	for (const std::size_t record : *all) {
		const Usable one{le32(entry, record + 8), le32(entry, record + 0x14), le32(entry, record + 0x3C) & 15, std::bit_cast<float>(le32(entry, record + 0x44)), std::bit_cast<float>(le32(entry, record + 0x48)), le32(entry, record + 0x24), (le32(entry, record + 0x3C) & kSatchel) != 0, le32(entry, record + 0x5C), le32(entry, record + 0xC), le32(entry, record + 0x4C)};
		if (one.node == 0 || one.variable == 0) {
			continue;
		}
		if (!(one.radius >= 0 && one.radius < 1e4f) || !(std::abs(one.height) < 1e4f)) {
			return std::unexpected(corrupt("how near"));
		}
		out.push_back(one);
	}
	return out;
}

}  // namespace socom::formats
