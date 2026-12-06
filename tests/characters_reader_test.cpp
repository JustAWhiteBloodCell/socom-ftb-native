#include <bit>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "formats/characters.h"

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

// A vector (docs/re/characters.md): begin, end, room, size, and its own place.
void vector(Bytes &bytes, std::size_t at, std::uint32_t begin, std::uint32_t count) {
	put(bytes, at, begin);
	put(bytes, at + 4, begin + 4 * count);
	put(bytes, at + 8, begin + 4 * count);
	put(bytes, at + 12, 4 * count);
	put(bytes, at + 16, static_cast<std::uint32_t>(at));
}

// FTB1's layout (docs/re/missions-ftb1.md), made up: one character with two items and the one piece of gear.
constexpr std::uint32_t kTable = 0x48, kCharacter = 0x50, kItems = kCharacter + 0x3C0, kWorn = kItems + 8, kGearTable = kWorn + 4, kGear = kGearTable + 4,
						kEnd = kGear + 0x2C;
constexpr std::uint32_t kName = 0x1111, kModel = 0x2222, kBone = 0x3333, kPiece = 0x4444, kPieceModel = 0x5555;

Bytes makeFtb1() {
	Bytes out(kEnd);
	vector(out, 0x18, kTable, 1);
	put(out, kTable, kCharacter);
	vector(out, 0x2C, kGearTable, 1);
	put(out, kGearTable, kGear);
	put(out, kCharacter, kName);
	put(out, kCharacter + 4, kModel);
	for (const std::uint32_t empty : {0x258u, 0x26Cu, 0x2A8u}) {
		vector(out, kCharacter + empty, kItems, 0);
	}
	vector(out, kCharacter + 0x280, kItems, 1);  // its kind's name, the first item's word as it happens
	vector(out, kCharacter + 0x294, kItems, 2);
	put(out, kItems, 0xAAAA);
	put(out, kItems + 4, 0xBBBB);
	vector(out, kCharacter + 0x2C0, kWorn, 1);
	put(out, kWorn, 0);
	for (std::uint32_t i = 0; i < 6; ++i) {
		putFloat(out, kCharacter + 0x340 + 4 * i, 10.0f + static_cast<float>(i));
		putFloat(out, kCharacter + 0x358 + 4 * i, 20.0f + static_cast<float>(i));
	}
	putFloat(out, kCharacter + 0x338, 0.5f);
	put(out, kCharacter + 0x3BC, kCharacter);
	put(out, kGear + 4, kBone);
	put(out, kGear + 8, kPiece);
	put(out, kGear + 0xC, kPieceModel);
	putFloat(out, kGear + 0x10, 1);
	putFloat(out, kGear + 0x14, 2);
	putFloat(out, kGear + 0x18, 3);
	put(out, kGear + 0x28, kGear);
	return out;
}

void testFtb1() {
	const Characters3c0 reader;
	const auto read = reader.read(makeFtb1());
	if (!read) {
		check(false, "reads: " + read.error().message);
		return;
	}
	check(read->types.size() == 1 && read->gear.size() == 1 && read->mounts.size() == 1, "one of each");
	if (read->types.size() != 1 || read->gear.size() != 1 || read->mounts.size() != 1) {
		return;
	}
	const Characters::Type &type = read->types.front();
	check(type.name == kName && type.model == kModel, "name and model");
	check(type.items == std::vector<std::uint32_t>{0xAAAA, 0xBBBB} && type.gear == std::vector<std::size_t>{0} && type.textures.empty(), "its lists");
	check(type.kind == 0xAAAA, "its kind, the one name at 280");
	check(type.whole[0] == 10 && type.whole[5] == 15 && type.armour[0] == 20 && type.armour[5] == 25 && type.concealment == 0.5f, "its numbers");
	// The piece has a mount of its own name, on its bone, at its place.
	const Characters::Gear &gear = read->gear.front();
	const Characters::Mount &mount = read->mounts.front();
	check(gear.name == kPiece && gear.model == kPieceModel && gear.mount == kPiece, "gear");
	check(mount.name == kPiece && mount.bone == kBone && mount.place[12] == 1 && mount.place[13] == 2 && mount.place[14] == 3 && mount.place[0] == 1, "its mount");
}

// FTB2's reader is parseCharacters as it is.
void testFtb2() {
	const Bytes bytes(0x80);
	const auto read = Characters4d4().read(bytes);
	const auto parsed = parseCharacters(bytes);
	check(!read && !parsed && read.error().message == parsed.error().message, "FTB2's is parseCharacters");
	check(Characters4d4().layout() != Characters3c0().layout(), "two layouts");
}

void testNoKind() {
	Bytes bytes = makeFtb1();
	vector(bytes, kCharacter + 0x280, kItems, 0);
	const auto read = Characters3c0().read(bytes);
	check(read && read->types.size() == 1 && read->types.front().kind == 0, "no kind is 0");
}

void testHostile() {
	const Bytes good = makeFtb1();
	const auto reject = [&](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = Characters3c0().read(bad);
		check(!result && result.error().code == ErrorCode::Corrupt, what + (result ? " (read)" : ""));
	};
	for (const std::size_t size : {std::size_t{0}, std::size_t{0x20}, std::size_t{kTable}, std::size_t{kCharacter + 0x100}, std::size_t{kEnd - 1}}) {
		reject("cut at " + std::to_string(size), [&](Bytes &b) { b.resize(size); });
	}
	reject("characters not their own vector", [](Bytes &b) { put(b, 0x18 + 16, 0); });
	reject("a character elsewhere", [](Bytes &b) { put(b, kTable, kEnd - 0x10); });
	reject("a character's own place", [](Bytes &b) { put(b, kCharacter + 0x3BC, 0); });
	reject("gear's own place", [](Bytes &b) { put(b, kGear + 0x28, 0); });
	reject("gear not there", [](Bytes &b) { put(b, kWorn, 1); });
	reject("items outside", [](Bytes &b) { put(b, kCharacter + 0x294 + 4, 0xFFFFFFF0); });
	reject("two kinds", [](Bytes &b) { vector(b, kCharacter + 0x280, kItems, 2); });
	reject("a kind outside", [](Bytes &b) { put(b, kCharacter + 0x280, 0xFFFFFFF0); });
	reject("no number for health", [](Bytes &b) { put(b, kCharacter + 0x340, 0x7FC00000); });
	reject("health below nothing", [](Bytes &b) { putFloat(b, kCharacter + 0x358, -1); });
	reject("concealment far off", [](Bytes &b) { putFloat(b, kCharacter + 0x338, 1e9f); });
	reject("gear far away", [](Bytes &b) { putFloat(b, kGear + 0x10, 1e9f); });
}

}  // namespace

int main() {
	testFtb1();
	testFtb2();
	testNoKind();
	testHostile();
	if (failures != 0) {
		std::fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	std::puts("characters_reader_test: all passed");
	return 0;
}
