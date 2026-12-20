#include <bit>
#include <cmath>
#include <cstdio>
#include <functional>
#include <utility>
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

// Thousandths, as the layout keeps them.
bool near(float a, float b) { return std::abs(a - b) < 1e-5f; }

// FTB1's layout (docs/re/missions-ftb1.md), made up: one weapon with one point, one other thing and two attachments.
constexpr std::uint32_t kWeapons = 0xA0, kOthers = 0xA4, kAttachments = 0xA8, kPoints = 0xB0, kWeapon = 0xC0, kPoint = kWeapon + 0x40,
						kOther = kPoint + 0x20, kAttachment = kOther + 0x20, kSecond = kAttachment + 0x168, kAmmunitionList = kSecond + 0x168,
						kAmmunition = kAmmunitionList + 4, kParameters = kAmmunition + 0x3C, kEnd = kParameters + 0xA4;
constexpr std::uint32_t kName = 0x1111, kModel = 0x2222, kSort = 0x3333, kOtherName = 0x4444, kOtherModel = 0x5555, kPiece = 0x6666, kPieceModel = 0x7777,
						kScopeSort = 0x8888, kRound = 0x9999, kRoundModel = 0xAAAA;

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
	put(out, kSecond + 0x164, kScopeSort);
	// One kind of ammunition, and the weapon's parameters with three stances.
	list(out, 0x74, kAmmunitionList, 1);
	put(out, kAmmunitionList, kAmmunition);
	put(out, kAmmunition, kAmmunition);
	put(out, kAmmunition + 4, kRound);
	put(out, kAmmunition + 0x18, 2500 | 3u << 16);
	putFloat(out, kAmmunition + 0x1C, 400);
	put(out, kAmmunition + 0x20, 2500 | 250u << 17);
	put(out, kAmmunition + 0x24, 1500);
	put(out, kAmmunition + 0x2C, 700 | 1000u << 16);
	put(out, kAmmunition + 0x34, kRoundModel);
	put(out, kWeapon + 0x18, kParameters);
	put(out, kWeapon + 0x158, 50000u << 16);  // its weight, inside the attachment's record here, at a place it does not read
	put(out, kParameters, kParameters);
	put(out, kParameters + 4, 0);
	put(out, kParameters + 8, 1500);
	put(out, kParameters + 0xC, 6 | 30u << 15);
	put(out, kParameters + 0x10, 5);
	put(out, kParameters + 0x14, 80);
	out[kParameters + 0x1D] = std::byte{209};
	out[kParameters + 0x1E] = std::byte{200};
	putFloat(out, kParameters + 0x20, 0.22f);
	putFloat(out, kParameters + 0x24, 300);
	putFloat(out, kParameters + 0x28, 150);
	putFloat(out, kParameters + 0x2C, 60);
	// Crouching: the M4A1's, as the spec gives them.
	const std::size_t crouching = kParameters + 0x5C + 24;
	for (const auto &[at, value] : {std::pair<std::size_t, std::uint8_t>{7, 28}, {8, 4}, {9, 52}, {0xA, 4}, {0xB, 25}}) {
		out[crouching + at] = std::byte{value};
	}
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
	if (!firearms) {
		check(false, "firearms: " + firearms.error().message);
		return;
	}
	check(firearms->weapons.size() == 1 && firearms->ammunition.size() == 1 && firearms->attachments.size() == 2 && firearms->scopes.empty(), "one firearm, one round, two attachments, no scopes");
	if (firearms->weapons.size() != 1 || firearms->ammunition.size() != 1 || firearms->attachments.size() != 2) {
		return;
	}
	const Firearm &gun = firearms->weapons.front();
	check(gun.name == kName && gun.sort == kSort && gun.ammunition == 0 && near(gun.damage, 1.5f), "the firearm");
	check(gun.magazines == 6 && gun.rounds == 30 && gun.modes == 5 && near(gun.interval, 0.08f), "its magazines and modes");
	check(gun.farthest == 300 && gun.effective == 150 && gun.lock == 60 && gun.settle == 0, "its ranges, and no wait");
	check(std::abs(gun.weight - 50) < 1e-3f, "its weight, in thousandths");
	check(gun.accuracy[0] == 200.0f / 255 && gun.accuracy[1] == 209.0f / 255 && gun.wander == 0.22f, "its accuracy, lowest first");
	const Firearm::Cone &crouched = gun.cones[1];
	check(crouched.base == 1 && crouched.most == 25 && crouched.kick == 7 && crouched.opens == 60 && crouched.recovery == 52, "crouching: the stance's bytes");
	check(gun.cones[0] == Firearm::Cone{} && gun.cones[2] == Firearm::Cone{}, "the other stances, of zeros");
	const Ammunition &round = firearms->ammunition.front();
	check(round.name == kRound && near(round.damage, 2.5f) && near(round.blast, 2.5f) && round.radius == 3 && near(round.fuse, 1.5f) && round.speed == 400 && round.model == kRoundModel && !round.dazzles, "the round");
	check(round.heard == 700 && round.struck == 250, "how far its shot is heard, the lower half of 2C, and its strike, the top of 20");
	check(firearms->attachments[1].name == kPiece && firearms->attachments[1].sort == kScopeSort, "an attachment's sort");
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

// FTB1's effects: two in the list at B4, the weapon's own list of one at 38 of its parameters, and the first attachment a barrel's.
constexpr std::uint32_t kEffectList = kEnd, kEffect = kEffectList + 8, kStruck = kEffect + 0x34, kOwn = kStruck + 0x34, kWithEffects = kOwn + 4;
constexpr std::uint32_t kScript = 0xBBBB, kMaterial = 0xCCCC, kSilencer = 0xDDDD;

Bytes makeEffects() {
	Bytes out = makeFtb1();
	out.resize(kWithEffects);
	list(out, 0xB4, kEffectList, 2);
	put(out, kEffectList, kEffect);
	put(out, kEffectList + 4, kStruck);
	put(out, kEffect, kEffect);
	put(out, kEffect + 4, 150u << 16);
	put(out, kEffect + 0x18, 0x09390818);
	put(out, kEffect + 0x20, kScript);
	put(out, kStruck, kStruck);
	put(out, kStruck + 4, 1000u << 16);
	put(out, kStruck + 0x18, kEffectImpact);
	put(out, kStruck + 0x30, kMaterial);
	list(out, kParameters + 0x38, kOwn, 1);
	put(out, kOwn, 1);
	put(out, kAttachment + 8, kSilencer);
	put(out, kAttachment + 0x164, kBarrel);
	return out;
}

void testEffects() {
	const auto read = Weapons004().effects(makeEffects());
	if (!read) {
		check(false, "effects: " + read.error().message);
		return;
	}
	check(read->effects.size() == 2 && read->effects[0].farthest == 150 && read->effects[0].sort == kEffectFlash && read->effects[0].script == kScript,
		  "a flash, its sort the low ten bits");
	check(read->effects.size() == 2 && read->effects[1].sort == kEffectImpact && read->effects[1].material == kMaterial, "and what a shot shows on a material");
	check(read->weapons.size() == 1 && read->weapons[0].name == kName && read->weapons[0].effects == std::vector<std::size_t>{1}, "the weapon's own, at 38 of its parameters");
	check(read->barrels == std::vector<std::uint32_t>{kSilencer}, "the attachment that goes to the end of a barrel");
	const auto reject = [](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bad = makeEffects();
		damage(bad);
		check(!Weapons004().effects(bad), what);
	};
	reject("a number past the effects", [](Bytes &b) { put(b, kOwn, 2); });
	reject("parameters far away", [](Bytes &b) { put(b, kWeapon + 0x18, 0xFFFFFFF0); });
	reject("an effect elsewhere", [](Bytes &b) { put(b, kStruck, 0); });
	for (const std::size_t size : {std::size_t{kEffect + 0x20}, std::size_t{kOwn + 2}}) {
		reject("cut at " + std::to_string(size), [&](Bytes &b) { b.resize(size); });
	}
}

void testHostile() {
	const Bytes good = makeFtb1();
	const auto reject = [&](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = Weapons004().models(bad);
		check(!result && result.error().code == ErrorCode::Corrupt, what + (result ? " (read)" : ""));
	};
	for (const std::size_t size : {std::size_t{0}, std::size_t{0x60}, std::size_t{kWeapons}, std::size_t{kPoint + 0x10}, std::size_t{kSecond + 0x100}, std::size_t{kAmmunitionList - 1}}) {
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

	const auto refuse = [&](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = Weapons004().firearms(bad);
		check(!result && result.error().code == ErrorCode::Corrupt, "firearms: " + what + (result ? " (read)" : ""));
	};
	for (const std::size_t size : {std::size_t{0}, std::size_t{kAmmunition + 0x20}, std::size_t{kParameters + 0x60}, std::size_t{kEnd - 1}}) {
		refuse("cut at " + std::to_string(size), [&](Bytes &b) { b.resize(size); });
	}
	refuse("parameters elsewhere", [](Bytes &b) { put(b, kParameters, 0); });
	refuse("parameters past the end", [](Bytes &b) { put(b, kWeapon + 0x18, kEnd - 8); });
	refuse("ammunition that is not there", [](Bytes &b) { put(b, kParameters + 4, 1); });
	refuse("a range of no number", [](Bytes &b) { put(b, kParameters + 0x24, 0x7FC00000); });
	refuse("a range below nothing", [](Bytes &b) { putFloat(b, kParameters + 0x28, -1); });
	refuse("wander of no number", [](Bytes &b) { put(b, kParameters + 0x20, 0x7FC00000); });
	refuse("a round's own place", [](Bytes &b) { put(b, kAmmunition, 0); });
	refuse("no list of rounds", [](Bytes &b) { put(b, 0x78, kAmmunitionList - 4); });
}

}  // namespace

int main() {
	testFtb1();
	testFtb2();
	testEffects();
	testHostile();
	if (failures != 0) {
		std::fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	std::puts("weapon_reader_test: all passed");
	return 0;
}
