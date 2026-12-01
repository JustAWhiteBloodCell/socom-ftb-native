#include "formats/weapon.h"

#include <bit>
#include <string>

namespace socom::formats {

namespace {

constexpr std::size_t kName = 0x190, kOwn = 0x194;
constexpr std::size_t kWeapon = 0x1DC, kAmmunition = 0x1D8, kParameters = 0xF0;  // as much of each as is read
constexpr std::size_t kCones = 0x78, kConeSize = 0x28;
constexpr float kThousandth = 0.001f, kMost = 100'000;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "weapons: " + what}; }

// The low half of a word, in thousandths.
float low(std::span<const std::byte> bytes, std::size_t at) { return static_cast<float>(le32(bytes, at) & 0xFFFF) * kThousandth; }

// Offsets of records that know their own place.
std::expected<std::vector<std::size_t>, Error> readRecords(std::span<const std::byte> entry, std::size_t at, std::size_t size) {
	if (!node::fits(entry, at, 8)) {
		return std::unexpected(corrupt("list outside the entry"));
	}
	auto records = node::readList(entry, at);
	if (!records) {
		return records;
	}
	for (const std::size_t record : *records) {
		if (!node::fits(entry, record, size) || le32(entry, record + kOwn) != record) {
			return std::unexpected(corrupt("record"));
		}
	}
	return records;
}

}  // namespace

std::expected<Firearms, Error> parseFirearms(std::span<const std::byte> entry) {
	const auto weapons = readRecords(entry, 0x64, kWeapon), ammunition = readRecords(entry, 0x74, kAmmunition);
	if (!weapons || !ammunition) {
		return std::unexpected(!weapons ? weapons.error() : ammunition.error());
	}
	Firearms out;
	for (const std::size_t at : *ammunition) {
		const std::uint32_t blast = le32(entry, at + 0x19C);
		out.ammunition.push_back({le32(entry, at + kName), low(entry, at + 0x1A8), low(entry, at + 0x19C), static_cast<float>(blast >> 16), low(entry, at + 0x1B0), le32(entry, at + 0x1B8) != 0 && (blast & 0xFFFF) == 0});
	}
	for (const std::size_t at : *weapons) {
		const std::size_t p = le32(entry, at + 0x19C);
		if (!node::fits(entry, p, kParameters) || le32(entry, p) != p) {
			return std::unexpected(corrupt("parameters of a weapon"));
		}
		const auto number = [&](std::size_t from) { return std::bit_cast<float>(le32(entry, from)); };
		Firearm weapon;
		weapon.name = le32(entry, at + kName);
		weapon.text = le32(entry, at + 0x198);
		weapon.sort = le32(entry, at + 0x1A4);
		weapon.ammunition = le32(entry, p + 4);
		weapon.damage = low(entry, p + 8);
		weapon.magazines = static_cast<std::uint16_t>(le32(entry, p + 0x10) & 0x7FFF);
		weapon.rounds = static_cast<std::uint16_t>(le32(entry, p + 0x10) >> 15 & 0xFFFF);
		weapon.modes = static_cast<std::uint8_t>(le32(entry, p + 0x14) & 0xF);
		weapon.interval = low(entry, p + 0x18);
		weapon.farthest = number(p + 0x28);
		weapon.effective = number(p + 0x2C);
		weapon.lock = number(p + 0x30);
		weapon.settle = number(at + 0x1D8);
		for (const float value : {weapon.farthest, weapon.effective, weapon.lock, weapon.settle}) {
			if (!(value >= 0 && value <= kMost)) {
				return std::unexpected(corrupt("number of a weapon"));
			}
		}
		if (weapon.ammunition >= out.ammunition.size()) {
			return std::unexpected(corrupt("ammunition that is not there"));
		}
		for (std::size_t i = 0; i < weapon.cones.size(); ++i) {
			const std::size_t from = p + kCones + kConeSize * i;
			const std::uint32_t word = le32(entry, from);
			const auto byte = [&](int n) { return static_cast<float>(word >> (8 * n) & 0xFF); };
			weapon.cones[i] = {byte(1), byte(2), byte(3), static_cast<float>(le32(entry, from + 4) >> 16) * kThousandth};
		}
		out.weapons.push_back(weapon);
	}
	return out;
}

}  // namespace socom::formats
