#include "formats/actions.h"

#include <bit>
#include <cmath>
#include <optional>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kList = 0x14;
constexpr std::uint32_t kStartsHidden = 1u << 27;
constexpr std::uint32_t kSatchel = 0x40000;

// Where a record's words are. Both discs' records have the node at 8, the one seen of it at C and the other at 10;
// the rest are at their own places (docs/re/actions.md). A record's size tells them apart.
struct Layout {
	std::size_t size;
	std::size_t variable, script, way;
	unsigned wayShift;  // the way is the low four bits from here
	std::size_t near, sides, flags;
	std::optional<std::size_t> text;  // a hash of the text; FTB1 has the text itself
	bool satchels;                    // whether bit 40000 of the way's word says a satchel is taken
	// FTB1 says by the way, not by the sides, what only the teammate does on an order; it is read as FTB2's way 2 for the teammate.
	std::optional<std::uint32_t> mateWay;
};
constexpr Layout kSecondDisc{100, 0x14, 0x24, 0x3C, 0, 0x44, 0x4C, 0x58, 0x5C, true, std::nullopt};
constexpr Layout kFirstDisc{116, 0x20, 0x24, 0x34, 16, 0x3C, 0x44, 0x50, std::nullopt, false, 3};
constexpr std::uint32_t kOrderedWay = 2, kTeammates = 0x200000;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "actions: " + what}; }

struct Records {
	Layout layout;
	std::vector<std::size_t> at;
};

std::expected<Records, Error> records(std::span<const std::byte> entry) {
	if (entry.size() < kList) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t end = le32(entry, 4);
	if (le32(entry, 0) != kList || le32(entry, 8) != end || end < kList || end > entry.size() || (end - kList) % 4 != 0) {
		return std::unexpected(corrupt("list"));
	}
	const std::size_t count = (end - kList) / 4, rest = entry.size() - end;
	Records out{kSecondDisc, {}};
	if (count == 0) {
		if (rest != 0) {
			return std::unexpected(corrupt("record count"));
		}
		return out;
	}
	if (rest == count * kFirstDisc.size) {
		out.layout = kFirstDisc;
	} else if (rest != count * kSecondDisc.size) {
		return std::unexpected(corrupt("record count"));
	}
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t record = end + out.layout.size * i;
		if (le32(entry, kList + 4 * i) != record) {
			return std::unexpected(corrupt("record position"));
		}
		out.at.push_back(record);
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
	for (const std::size_t record : all->at) {
		const std::uint32_t first = le32(entry, record + 8), other = le32(entry, record + 0x10);
		if (first != 0 && (le32(entry, record + all->layout.flags) & kStartsHidden) != 0) {
			hidden.insert(first);
		}
		// What takes the first one's place later.
		if (other != 0 && other != first) {
			hidden.insert(other);
		}
	}
	return hidden;
}

std::expected<std::vector<Usable>, Error> parseUsables(std::span<const std::byte> entry) {
	const auto all = records(entry);
	if (!all) {
		return std::unexpected(all.error());
	}
	std::vector<Usable> out;
	const Layout &l = all->layout;
	for (const std::size_t record : all->at) {
		const std::uint32_t way = le32(entry, record + l.way);
		const bool ordered = l.mateWay && ((way >> l.wayShift) & 15) == *l.mateWay;
		const Usable one{le32(entry, record + 8),
						 le32(entry, record + l.variable),
						 ordered ? kOrderedWay : (way >> l.wayShift) & 15,
						 std::bit_cast<float>(le32(entry, record + l.near)),
						 std::bit_cast<float>(le32(entry, record + l.near + 4)),
						 le32(entry, record + l.script),
						 l.satchels && (way & kSatchel) != 0,
						 l.text ? le32(entry, record + *l.text) : 0,
						 le32(entry, record + 0xC),
						 ordered ? kTeammates : le32(entry, record + l.sides)};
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
