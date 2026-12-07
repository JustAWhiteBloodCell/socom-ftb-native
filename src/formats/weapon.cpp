#include "formats/weapon.h"

#include <bit>
#include <cmath>
#include <map>
#include <string>

#include "formats/names.h"

namespace socom::formats {

namespace {

constexpr std::size_t kName = 0x190, kOwn = 0x194, kCost = 4, kInfluence = 8;
constexpr std::size_t kWeapon = 0x1DC, kAmmunition = 0x1D8, kParameters = 0xF0;  // as much of each as is read
constexpr std::size_t kCones = 0x78, kConeSize = 0x28;
constexpr std::size_t kAttachment = 0x1D0, kMostSteps = 16;  // the last is ours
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

std::expected<std::vector<Scope>, Error> readScopes(std::span<const std::byte> entry, std::vector<Attachment> &all) {
	if (!node::fits(entry, 0x54, 8) || !node::fits(entry, 0x94, 8)) {
		return std::unexpected(corrupt("list outside the entry"));
	}
	const auto magnifications = node::readList(entry, 0x54), attachments = node::readList(entry, 0x94);
	if (!magnifications || !attachments) {
		return std::unexpected(!magnifications ? magnifications.error() : attachments.error());
	}
	std::map<std::uint32_t, float> named;
	for (const std::size_t at : *magnifications) {
		if (!node::fits(entry, at, 12) || le32(entry, at) != at) {
			return std::unexpected(corrupt("magnification"));
		}
		const float times = std::bit_cast<float>(le32(entry, at + 8));
		if (!(times >= 1 && times <= 100)) {
			return std::unexpected(corrupt("how many times nearer"));
		}
		named[le32(entry, at + 4)] = times;
	}
	std::vector<Scope> out;
	for (const std::size_t at : *attachments) {
		if (!node::fits(entry, at, kAttachment)) {
			return std::unexpected(corrupt("attachment"));
		}
		all.push_back({le32(entry, at + kName), le32(entry, at + 0x1A0), le32(entry, at + kCost), le32(entry, at + kInfluence), le32(entry, at + 0x198)});
		if (all.back().sort != kScope) {
			continue;
		}
		const auto steps = node::readList(entry, at + 0x1C4);
		if (!steps || steps->size() > kMostSteps) {
			return std::unexpected(corrupt("steps of a scope"));
		}
		Scope scope{le32(entry, at + kName)};
		for (const std::size_t name : *steps) {
			const auto found = named.find(static_cast<std::uint32_t>(name));
			if (found == named.end()) {
				return std::unexpected(corrupt("a magnification that is not there"));
			}
			scope.times.push_back(found->second);
		}
		out.push_back(std::move(scope));
	}
	return out;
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
		const float speed = std::bit_cast<float>(le32(entry, at + 0x1A4));
		out.ammunition.push_back({le32(entry, at + kName), low(entry, at + 0x1A8), low(entry, at + 0x19C), static_cast<float>(blast >> 16), low(entry, at + 0x1B0), le32(entry, at + 0x1B8) != 0 && (blast & 0xFFFF) == 0, std::isfinite(speed) && speed > 0 ? speed : 0, le32(entry, at + 0x1D0),
									 static_cast<float>(le32(entry, at + 0x1BC) & 0xFFFF), static_cast<float>(le32(entry, at + 0x1A8) >> 17)});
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
		// Key names in the record, which the table has by their CRC-32. docs/re/weapons.md
		const auto key = [&](std::size_t from) -> std::uint32_t {
			constexpr std::size_t kLongest = 64;
			std::string name;
			for (std::size_t i = 0; i < kLongest; ++i) {
				const auto c = static_cast<char>(entry[at + from + i]);
				if (c == '\0') {
					return name.empty() ? 0 : nameHash(name);
				}
				name += c;
			}
			return 0;
		};
		weapon.title = key(0x0C);
		weapon.about = key(0x4C);
		weapon.cost = le32(entry, at + kCost);
		weapon.influence = le32(entry, at + kInfluence);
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
			const std::uint32_t climbs = le32(entry, from + 8);
			weapon.cones[i] = {byte(1), byte(2), byte(3), static_cast<float>(le32(entry, from + 4) >> 16) * kThousandth, static_cast<float>(climbs & 0xFF), static_cast<float>(climbs >> 8 & 0xFF), number(from + 12), number(from + 16)};
			for (const float rate : {weapon.cones[i].falls, weapon.cones[i].rises}) {
				if (!(rate >= 0 && rate <= 1000)) {
					return std::unexpected(corrupt("how the view comes back"));
				}
			}
		}
		out.weapons.push_back(weapon);
	}
	auto scopes = readScopes(entry, out.attachments);
	if (!scopes) {
		return std::unexpected(scopes.error());
	}
	out.scopes = std::move(*scopes);
	return out;
}

}  // namespace socom::formats
