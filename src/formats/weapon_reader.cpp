#include "formats/weapon_reader.h"

#include <bit>
#include <cmath>
#include <string>

namespace socom::formats {

namespace {

// FTB1's records, as much of each as is read. docs/re/missions-ftb1.md
constexpr std::size_t kWeapon = 0x40, kAttachment = 0x168, kOther = 0x20, kPoint = 0x20;
constexpr float kFarthest = 1000;  // from the weapon, of a point

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "weapons-004: " + what}; }

// Offsets between a begin and an end at `at`, each of a record of `size` bytes that has its own offset first.
std::expected<std::vector<std::size_t>, Error> records(std::span<const std::byte> entry, std::size_t at, std::size_t size) {
	if (!node::fits(entry, at, 8)) {
		return std::unexpected(corrupt("list outside the entry"));
	}
	auto out = node::readList(entry, at);
	if (!out) {
		return std::unexpected(corrupt("list"));
	}
	for (const std::size_t record : *out) {
		if (!node::fits(entry, record, size) || le32(entry, record) != record) {
			return std::unexpected(corrupt("record"));
		}
	}
	return out;
}

}  // namespace

std::expected<Weapons, Error> Weapons190::models(std::span<const std::byte> entry) const { return parseWeapons(entry); }

std::expected<Firearms, Error> Weapons190::firearms(std::span<const std::byte> entry) const { return parseFirearms(entry); }

std::expected<Weapons, Error> Weapons004::models(std::span<const std::byte> entry) const {
	// The lists are where FTB2's are in the head.
	const auto weapons = records(entry, 0x64, kWeapon), others = records(entry, 0x84, kOther), attachments = records(entry, 0x94, kAttachment);
	if (!weapons || !others || !attachments) {
		return std::unexpected(!weapons ? weapons.error() : !others ? others.error() : attachments.error());
	}
	Weapons out;
	for (const std::size_t at : *attachments) {
		out.attachments.push_back({le32(entry, at + 8), le32(entry, at + 0x1C), 0});
	}
	for (const std::size_t at : *others) {
		out.others.push_back({le32(entry, at + 4), le32(entry, at + 0x18), 0});
	}
	std::size_t listed = 0;
	for (const std::size_t at : *weapons) {
		const auto points = records(entry, at + 0x38, kPoint);
		listed += points ? points->size() : 0;
		if (!points || listed > entry.size() / 4) {
			return std::unexpected(points ? corrupt("points of a weapon") : points.error());
		}
		Weapons::Weapon weapon{le32(entry, at + 4), le32(entry, at + 0x1C), le32(entry, at + 0x20), {}, 0};
		for (const std::size_t point : *points) {
			// The attachment's number, then a position and angles, as FTB2's.
			const std::size_t number = le32(entry, point + 4);
			std::array<float, 6> place{};
			for (std::size_t i = 0; i < place.size(); ++i) {
				place[i] = std::bit_cast<float>(le32(entry, point + 8 + 4 * i));
				if (!(std::abs(place[i]) < kFarthest)) {
					return std::unexpected(corrupt("place of a point"));
				}
			}
			if (number >= out.attachments.size()) {
				return std::unexpected(corrupt("a point for an attachment that is not there"));
			}
			weapon.points.push_back({number, placeOf({place[0], place[1], place[2]}, {place[3], place[4], place[5]})});
		}
		out.weapons.push_back(std::move(weapon));
	}
	return out;
}

std::expected<Firearms, Error> Weapons004::firearms(std::span<const std::byte> /*entry*/) const {
	return std::unexpected(Error{ErrorCode::Unsupported, "weapons-004: how the first game's shots scatter is not known (docs/open-items.md O39)"});
}

}  // namespace socom::formats
