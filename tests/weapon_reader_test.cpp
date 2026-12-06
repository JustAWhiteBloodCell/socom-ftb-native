#include <bit>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "formats/weapon_reader.h"

using namespace socom::formats;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put(Bytes &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void putFloat(Bytes &bytes, std::size_t at, float value) { put(bytes, at, std::bit_cast<std::uint32_t>(value)); }

// FTB1's layout (docs/re/missions-ftb1.md), made up: one weapon with one point, one other thing and two attachments.
constexpr std::uint32_t kWeapons = 0xA0, kOthers = 0xA4, kAttachments = 0xA8, kPoints = 0xB0, kWeapon = 0xC0, kPoint = kWeapon + 0x40,
						kOther = kPoint + 0x20, kAttachment = kOther + 0x20, kSecond = kAttachment + 0x168, kEnd = kSecond + 0x168;
constexpr std::uint32_t kName = 0x1111, kModel = 0x2222, kSort = 0x3333, kOtherName = 0x4444, kOtherModel = 0x5555, kPiece = 0x6666, kPieceModel = 0x7777;

void list(Bytes &bytes, std::size_t at, std::uint32_t begin, std::uint32_t count) {
	put(bytes, at, begin);
	put(bytes, at + 4, begin + 4 * count);
}

Bytes makeFtb1() {
	Bytes out(kEnd);
	list(out, 0x64, kWeapons, 1);
	list(out, 0x84, kOthers, 1);
	list(out, 0x94, kAttachments, 2);
	put(out, kWeapons, kWeapon);
	put(out, kOthers, kOther);
	put(out, kAttachments, kAttachment);
	put(out, kAttachments + 4, kSecond);
	put(out, kWeapon, kWeapon);
	put(out, kWeapon + 4, kName);
	put(out, kWeapon + 0x1C, kModel);
	put(out, kWeapon + 0x20, kSort);
	list(out, kWeapon + 0x38, kPoints, 1);
	put(out, kPoints, kPoint);
	put(out, kPoint, kPoint);
	put(out, kPoint + 4, 1);
	putFloat(out, kPoint + 8, 1.5f);
	putFloat(out, kPoint + 12, 0.25f);
	put(out, kOther, kOther);
	put(out, kOther + 4, kOtherName);
	put(out, kOther + 0x18, kOtherModel);
	put(out, kAttachment, kAttachment);
	put(out, kSecond, kSecond);
	put(out, kSecond + 8, kPiece);
	put(out, kSecond + 0x1C, kPieceModel);
	return out;
}

void testFtb1() {
	const Weapons004 reader;
	const auto read = reader.models(makeFtb1());
	if (!read) {
		check(false, "reads: " + read.error().message);
		return;
	}
	check(read->weapons.size() == 1 && read->others.size() == 1 && read->attachments.size() == 2, "one weapon, one other thing, two attachments");
	if (read->weapons.size() != 1 || read->others.size() != 1 || read->attachments.size() != 2) {
		return;
	}
	const Weapons::Weapon &weapon = read->weapons.front();
	check(weapon.name == kName && weapon.model == kModel && weapon.sort == kSort && weapon.text == 0, "the weapon");
	check(weapon.points.size() == 1 && weapon.points.front().attachment == 1 && weapon.points.front().place[12] == 1.5f && weapon.points.front().place[13] == 0.25f, "its point");
	check(read->others.front().name == kOtherName && read->others.front().model == kOtherModel, "the other thing");
	check(read->attachments[1].name == kPiece && read->attachments[1].model == kPieceModel && read->attachments[1].text == 0, "the attachment");
	const auto firearms = reader.firearms(makeFtb1());
	check(!firearms && firearms.error().code == ErrorCode::Unsupported && firearms.error().message.find("scatter") != std::string::npos, "shooting is not known, and says so");
}

// FTB2's reader is parseWeapons and parseFirearms as they are.
void testFtb2() {
	const Bytes bytes(0x40);
	const Weapons190 reader;
	const auto models = reader.models(bytes);
	const auto weapons = parseWeapons(bytes);
	const auto firearms = reader.firearms(bytes);
	const auto parsed = parseFirearms(bytes);
	check(!models && !weapons && models.error().message == weapons.error().message, "FTB2's models are parseWeapons");
	check(!firearms && !parsed && firearms.error().message == parsed.error().message, "FTB2's firearms are parseFirearms");
	check(reader.layout() != Weapons004().layout(), "two layouts");
}

void testHostile() {
	const Bytes good = makeFtb1();
	const auto reject = [&](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = Weapons004().models(bad);
		check(!result && result.error().code == ErrorCode::Corrupt, what + (result ? " (read)" : ""));
	};
	for (const std::size_t size : {std::size_t{0}, std::size_t{0x60}, std::size_t{kWeapons}, std::size_t{kPoint + 0x10}, std::size_t{kSecond + 0x100}, std::size_t{kEnd - 1}}) {
		reject("cut at " + std::to_string(size), [&](Bytes &b) { b.resize(size); });
	}
	reject("a list that ends before it begins", [](Bytes &b) { put(b, 0x68, kWeapons - 4); });
	reject("a list past the end", [](Bytes &b) { put(b, 0x98, kEnd + 4); });
	reject("a weapon elsewhere", [](Bytes &b) { put(b, kWeapons, kWeapon + 4); });
	reject("a weapon's own place", [](Bytes &b) { put(b, kWeapon, 0); });
	reject("an attachment's own place", [](Bytes &b) { put(b, kSecond, 0); });
	reject("another thing past the end", [](Bytes &b) { put(b, kOthers, kEnd - 8); });
	reject("a point's own place", [](Bytes &b) { put(b, kPoint, 0); });
	reject("a point for an attachment that is not there", [](Bytes &b) { put(b, kPoint + 4, 2); });
	reject("a point far away", [](Bytes &b) { putFloat(b, kPoint + 8, 1e9f); });
	reject("a point with no number", [](Bytes &b) { put(b, kPoint + 0x14, 0x7FC00000); });
	reject("points outside", [](Bytes &b) { put(b, kWeapon + 0x3C, 0xFFFFFFF0); });
}

}  // namespace

int main() {
	testFtb1();
	testFtb2();
	testHostile();
	if (failures != 0) {
		std::fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	std::puts("weapon_reader_test: all passed");
	return 0;
}
