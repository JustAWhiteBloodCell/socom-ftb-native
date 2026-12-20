#include "formats/weapon_reader.h"

#include <bit>
#include <algorithm>
#include <cmath>
#include <string>

namespace socom::formats {

namespace {

// FTB1's records, as much of each as is read. docs/re/missions-ftb1.md
constexpr std::size_t kWeapon = 0x40, kWeight = 0x158, kAttachment = 0x168, kOther = 0x20, kPoint = 0x20, kAmmunition = 0x3C;
// A weapon's parameters: to the end of the third stance's record.
constexpr std::size_t kStances = 0x5C, kStance = 24, kParameters = kStances + 3 * kStance;
constexpr float kFarthest = 1000;  // from the weapon, of a point
constexpr float kMostRange = 100'000, kMostWander = 10, kThousandth = 0.001f;
// The game's frames, in which the cone's opening pace is counted (docs/re/missions-ftb1.md).
constexpr float kFrames = 60;

float low(std::span<const std::byte> entry, std::size_t at) { return static_cast<float>(le32(entry, at) & 0xFFFF) * kThousandth; }
float number(std::span<const std::byte> entry, std::size_t at) { return std::bit_cast<float>(le32(entry, at)); }
float byte(std::span<const std::byte> entry, std::size_t at) { return static_cast<float>(std::to_integer<std::uint8_t>(entry[at])); }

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

std::expected<Firearms, Error> Weapons004::firearms(std::span<const std::byte> entry) const {
	const auto weapons = records(entry, 0x64, kWeapon), ammunition = records(entry, 0x74, kAmmunition), attachments = records(entry, 0x94, kAttachment);
	if (!weapons || !ammunition || !attachments) {
		return std::unexpected(!weapons ? weapons.error() : !ammunition ? ammunition.error() : attachments.error());
	}
	Firearms out;
	for (const std::size_t at : *ammunition) {
		// What dazzles is not known in this layout. How far a shot is heard is the lower half of 2C, in the game's units, the upper
		// half not known; how far its strike is, the top 15 bits of 20 (docs/re/missions-ftb1.md, Who is awake).
		const float speed = number(entry, at + 0x1C);
		out.ammunition.push_back({le32(entry, at + 4), low(entry, at + 0x20), low(entry, at + 0x18), static_cast<float>(le32(entry, at + 0x18) >> 16), low(entry, at + 0x24), false, std::isfinite(speed) && speed > 0 ? speed : 0, le32(entry, at + 0x34),
								  static_cast<float>(le32(entry, at + 0x2C) & 0xFFFF), static_cast<float>(le32(entry, at + 0x20) >> 17)});
	}
	for (const std::size_t at : *attachments) {
		out.attachments.push_back({le32(entry, at + 8), le32(entry, at + 0x164), 0, 0, 0});
	}
	for (const std::size_t at : *weapons) {
		const std::size_t p = le32(entry, at + 0x18);
		if (!node::fits(entry, p, kParameters) || le32(entry, p) != p) {
			return std::unexpected(corrupt("parameters of a weapon"));
		}
		// FTB2's parameters, less one word at C. docs/re/missions-ftb1.md
		Firearm weapon;
		weapon.name = le32(entry, at + 4);
		weapon.sort = le32(entry, at + 0x20);
		// In thousandths, the upper half of the word.
		if (!node::fits(entry, at, kWeight + 4)) {
			return std::unexpected(corrupt("weight of a weapon"));
		}
		weapon.weight = static_cast<float>(le32(entry, at + kWeight) >> 16) * kThousandth;
		weapon.ammunition = le32(entry, p + 4);
		weapon.damage = low(entry, p + 8);
		weapon.magazines = static_cast<std::uint16_t>(le32(entry, p + 0xC) & 0x7FFF);
		weapon.rounds = static_cast<std::uint16_t>(le32(entry, p + 0xC) >> 15 & 0xFFFF);
		weapon.modes = static_cast<std::uint8_t>(le32(entry, p + 0x10) & 0xF);
		weapon.interval = low(entry, p + 0x14);
		weapon.farthest = number(entry, p + 0x24);
		weapon.effective = number(entry, p + 0x28);
		weapon.lock = number(entry, p + 0x2C);
		weapon.wander = number(entry, p + 0x20);
		const float lowest = byte(entry, p + 0x1D) / 255, highest = byte(entry, p + 0x1E) / 255;
		weapon.accuracy = {std::min(lowest, highest), std::max(lowest, highest)};
		for (const float value : {weapon.farthest, weapon.effective, weapon.lock}) {
			if (!(value >= 0 && value <= kMostRange)) {
				return std::unexpected(corrupt("range of a weapon"));
			}
		}
		if (!(weapon.wander >= 0 && weapon.wander <= kMostWander)) {
			return std::unexpected(corrupt("how much an open cone scatters"));
		}
		if (weapon.ammunition >= out.ammunition.size()) {
			return std::unexpected(corrupt("ammunition that is not there"));
		}
		// Standing, crouching, prone. Of the view's swing only that it is there is known, so it is not read.
		for (std::size_t i = 0; i < weapon.cones.size(); ++i) {
			const std::size_t from = p + kStances + kStance * i;
			formats::Firearm::Cone &cone = weapon.cones[i];
			cone.base = byte(entry, from + 0xA) / 4;
			cone.most = byte(entry, from + 0xB);
			cone.kick = byte(entry, from + 7) / 4;
			cone.opens = byte(entry, from + 8) / 4 * kFrames;
			cone.recovery = byte(entry, from + 9);
		}
		out.weapons.push_back(weapon);
	}
	return out;
}

}  // namespace socom::formats
