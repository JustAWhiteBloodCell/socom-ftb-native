#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <string_view>

#include "formats/names.h"
#include "formats/weapon.h"

using namespace socom;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool close(float a, float b) { return std::abs(a - b) < 1e-4f; }

void put(Bytes &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void put(Bytes &bytes, std::size_t at, float value) { put(bytes, at, std::bit_cast<std::uint32_t>(value)); }

constexpr std::uint32_t kWeapon = 0x200, kParameters = 0x400, kAmmunition = 0x600, kMagnifications = kAmmunition + 2 * 0x1D8, kAttachments = kMagnifications + 2 * 12, kEnd = kAttachments + 0x1E0 + 0x1D8;

// One weapon and two kinds of ammunition.
Bytes make() {
	Bytes out(kEnd);
	const auto list = [&](std::size_t at, std::uint32_t words, std::initializer_list<std::uint32_t> values) {
		put(out, at, words);
		put(out, at + 4, static_cast<std::uint32_t>(words + 4 * values.size()));
		for (const std::uint32_t value : values) {
			put(out, words, value);
			words += 4;
		}
	};
	list(0x64, 0x100, {kWeapon});
	list(0x74, 0x110, {kAmmunition, kAmmunition + 0x1D8});
	for (std::uint32_t i = 0; i < 2; ++i) {
		const std::uint32_t at = kAmmunition + 0x1D8 * i;
		put(out, at + 0x190, 0xB0 + i);
		put(out, at + 0x194, at);
		put(out, at + 0x1A8, 0x00C80000 | (400 + 100 * i));
		put(out, at + 0x198, 0xF689FFABu);
		put(out, at + 0x19C, (110 + i) << 16 | 700);
		put(out, at + 0x1A4, i == 0 ? 0x43D48000u : 0x7FC00000u);
		put(out, at + 0x1B0, 0x27100000u | 2500);
		put(out, at + 0x1BC, 0x03E80000u | (200 + i));
		put(out, at + 0x1D0, 0xD0 + i);
	}
	// Two magnifications, a scope that has both, and something else.
	list(0x54, 0x120, {kMagnifications, kMagnifications + 12});
	list(0x94, 0x130, {kAttachments, kAttachments + 0x1E0});
	for (std::uint32_t i = 0; i < 2; ++i) {
		put(out, kMagnifications + 12 * i, kMagnifications + 12 * i);
		put(out, kMagnifications + 12 * i + 4, 0xD0 + i);
		put(out, kMagnifications + 12 * i + 8, 1.5f + 1.5f * static_cast<float>(i));
		put(out, kAttachments + 0x1E0 * i + 0x190, 0xE0 + i);
		put(out, kAttachments + 0x1E0 * i + 0x1C4, 0xFFFFFFF0u);
	}
	put(out, kAttachments + 0x1E0 + 0x1A0, 0xF7FB9763u);
	list(kAttachments + 0x1E0 + 0x1C4, kAttachments + 0x1E0 + 0x1D0, {0xD0u, 0xD1u});
	put(out, kAttachments + 0x1E0 + 4, 70u);
	put(out, kAttachments + 0x1E0 + 8, 80u);
	put(out, kAttachments + 0x1E0 + 0x198, 90u);
	put(out, kWeapon + 4, 50u);
	put(out, kWeapon + 8, 60u);
	put(out, kWeapon + 0x190, 0xAAu);
	put(out, kWeapon + 0x194, kWeapon);
	put(out, kWeapon + 0x1A4, 0xCCu);
	put(out, kWeapon + 0x198, 0xEEu);
	// The keys of more info: a name at 0C, and none at 4C.
	for (std::size_t i = 0; const char c : std::string_view("_1_TITLE_UI_MSG")) {
		out[kWeapon + 0x0C + i++] = static_cast<std::byte>(c);
	}
	put(out, kWeapon + 0x19C, kParameters);
	put(out, kWeapon + 0x1D8, 0.25f);
	put(out, kParameters, kParameters);
	put(out, kParameters + 4, 1u);
	put(out, kParameters + 8, 0x03E80000u | 2500);
	put(out, kParameters + 0x10, 31u << 15 | 10);
	put(out, kParameters + 0x14, 120u << 15 | 0x645);
	put(out, kParameters + 0x18, 0x00FA0000u | 74);
	put(out, kParameters + 0x28, 800.0f);
	put(out, kParameters + 0x2C, 450.0f);
	put(out, kParameters + 0x30, 400.0f);
	for (std::uint32_t i = 0; i < 3; ++i) {
		put(out, kParameters + 0x78 + 0x28 * i, 0x0A000000 | (14 - i) << 16 | (6 - i) << 8 | 0x7F);
		put(out, kParameters + 0x7C + 0x28 * i, (600 + i) << 16 | 0x7200);
		put(out, kParameters + 0x80 + 0x28 * i, 0x00050100u | (2 + i));
		put(out, kParameters + 0x84 + 0x28 * i, 5.0f);
		put(out, kParameters + 0x88 + 0x28 * i, 30.0f);
	}
	return out;
}

void testGood() {
	const auto read = formats::parseFirearms(make());
	check(read.has_value(), read ? "" : read.error().message);
	if (!read) {
		return;
	}
	check(read->ammunition.size() == 2 && read->ammunition[1].name == 0xB1 && close(read->ammunition[0].damage, 0.4f) && close(read->ammunition[1].damage, 0.5f) && close(read->ammunition[0].blast, 0.7f) && close(read->ammunition[1].radius, 111) && close(read->ammunition[0].fuse, 2.5f) && close(read->ammunition[0].speed, 425) && read->ammunition[1].speed == 0 && read->ammunition[1].model == 0xD1, "ammunition");
	check(read->ammunition[1].heard == 201 && read->ammunition[0].struck == 100, "how far a shot is heard, the lower half of 1BC, and its strike, the top of 1A8");
	check(read->weapons.size() == 1, "one weapon");
	const formats::Firearm &w = read->weapons.front();
	check(w.name == 0xAA && w.sort == 0xCC && w.ammunition == 1 && close(w.damage, 2.5f) && w.magazines == 10 && w.rounds == 31 && w.text == 0xEE, "what it takes");
	check(w.title == formats::nameHash("_1_TITLE_UI_MSG") && w.about == 0, "the keys of more info");
	check(w.modes == (formats::kSingle | formats::kBurst) && close(w.interval, 0.074f), "how it fires");
	check(close(w.farthest, 800) && close(w.effective, 450) && close(w.lock, 400) && close(w.settle, 0.25f), "how far");
	check(close(w.cones[0].base, 6) && close(w.cones[0].most, 14) && close(w.cones[0].recovery, 10) && close(w.cones[0].kick, 0.6f), "standing");
	check(close(w.cones[2].base, 4) && close(w.cones[2].most, 12) && close(w.cones[2].kick, 0.602f), "prone");
	check(close(w.cones[0].climb, 2) && close(w.cones[2].climb, 4) && close(w.cones[1].climbMore, 1) && close(w.cones[1].falls, 5) && close(w.cones[1].rises, 30), "what it does to the view");
	check(read->scopes.size() == 1 && read->scopes[0].name == 0xE1 && read->scopes[0].times == std::vector{1.5f, 3.0f}, "a scope");
	check(w.cost == 50 && w.influence == 60, "what it costs and needs");
	check(read->attachments.size() == 2 && read->attachments[0].name == 0xE0 && read->attachments[0].sort == 0 && read->attachments[1].sort == formats::kScope && read->attachments[1].cost == 70 && read->attachments[1].influence == 80 && read->attachments[1].text == 90, "attachments");
}

void testBad() {
	const Bytes good = make();
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseFirearms(bad), what);
	};
	refused(0x64, 0xFFFFFFF0, "a list outside");
	refused(0x68, 0x102, "half a word in a list");
	refused(0x100, kEnd, "a weapon outside");
	refused(kWeapon + 0x194, 0, "a weapon that is not where it says");
	refused(kWeapon + 0x19C, kEnd - 8, "parameters outside");
	refused(kWeapon + 0x19C, kParameters + 4, "parameters that are not where they say");
	refused(kParameters, 0, "parameters that say another place");
	refused(kParameters + 4, 2, "ammunition that is not there");
	refused(0x54, 0xFFFFFFF0, "magnifications outside");
	refused(0x94, 0xFFFFFFF0, "attachments outside");
	refused(0x120, kEnd - 8, "a magnification outside");
	refused(kMagnifications, 0, "a magnification that is not where it says");
	refused(kMagnifications + 8, 0x7FC00000, "a magnification that is no number");
	refused(kMagnifications + 8, 0, "a magnification of nothing");
	refused(0x130, kEnd - 0x100, "an attachment outside");
	refused(kAttachments + 0x1E0 + 0x1C4, kEnd + 4, "steps of a scope outside");
	refused(kAttachments + 0x1E0 + 0x1D0, 0xD7, "a step that is not there");
	refused(kParameters + 0x84, 0x7FC00000, "a rate that is no number");
	refused(kAmmunition + 0x194, 1, "ammunition that is not where it says");
	const float bad = std::numeric_limits<float>::quiet_NaN();
	for (const std::size_t at : {kParameters + 0x28, kParameters + 0x2C, kParameters + 0x30, kWeapon + 0x1D8}) {
		refused(at, std::bit_cast<std::uint32_t>(bad), "no number");
		refused(at, std::bit_cast<std::uint32_t>(-1.0f), "below nothing");
		refused(at, std::bit_cast<std::uint32_t>(1e30f), "far too much");
	}
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseFirearms(std::span(good).first(size)), "cut off at " + std::to_string(size));
	}
	std::mt19937 random(7);
	for (int i = 0; i < 20000; ++i) {
		Bytes other = good;
		for (unsigned k = random() % 4 + 1; k > 0; --k) {
			other[random() % other.size()] = static_cast<std::byte>(random());
		}
		(void)formats::parseFirearms(other);
	}
}

}  // namespace

int main() {
	testGood();
	testBad();
	return failures == 0 ? 0 : 1;
}
