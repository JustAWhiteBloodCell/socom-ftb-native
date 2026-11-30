// A list of missions that is made here.
#include <array>
#include <cstdio>
#include <random>
#include <string>

#include "formats/mission_list.h"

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

void put(Bytes &out, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		out[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

constexpr std::uint32_t kRecords = 0x20, kRecord = 0x38, kFirst = 0x100, kSecond = 0x300, kIntel = 0xD0;

// A place, a mission of the story, and one that is made up.
Bytes make() {
	Bytes out(0x500);
	put(out, 0x10, kRecords);
	put(out, 0x14, kRecords + 3 * kRecord);
	put(out, kRecords, 0xAAAA);
	const auto mission = [&](std::uint32_t number, std::uint32_t name, std::uint32_t block, std::uint32_t size) {
		put(out, kRecords + number * kRecord, name);
		put(out, kRecords + number * kRecord + 0x30, block);
		put(out, block + 0x1C, block + 0x90);
		put(out, block + 0x20, block + 0x90 + size);
		put(out, kRecords + number * kRecord + 0x24, kIntel);
		put(out, kRecords + number * kRecord + 0x2C, 2);
		for (std::uint32_t i = 0; i < 11; ++i) {
			put(out, block + 0x90 + 4 * i, 0x100 * number + i);
		}
		put(out, block + 0x94, name);
	};
	const std::array<std::uint32_t, 8> intel{0xFFFFFFCE, 0x11, 0, 0, 0xC8, 0x21, 0x22, 0x23};
	for (std::uint32_t i = 0; i < intel.size(); ++i) {
		put(out, kIntel + 4 * i, intel[i]);
	}
	mission(1, 0xBBBB, kFirst, 0x8C);
	mission(2, 0xCCCC, kSecond, 0x118);
	return out;
}

}  // namespace

int main() {
	const Bytes good = make();
	const auto list = formats::parseMissionList(good);
	check(list && list->size() == 1, list ? "the story's" : list.error().message);
	if (list && list->size() == 1) {
		const formats::MissionCard &one = (*list)[0];
		check(one.mission == 0xBBBB && one.level == 0x102 && one.title == 0x103 && one.briefing == 0x104 && one.terrain == 0x105 && one.overview == 0x108 && one.orders == 0x109 && one.picture == 0x10A, "what it says");
		check(one.intel == std::vector<formats::Intel>{{-50, 0x11, 0, 0}, {200, 0x21, 0x22, 0x23}}, "its intel");
	}
	const auto refused = [&](std::size_t at, std::uint32_t value) {
		Bytes bad = good;
		put(bad, at, value);
		return !formats::parseMissionList(bad);
	};
	check(refused(0x10, 0x21) && refused(0x14, kRecords + 1) && refused(0x14, 0xFFFFFFFF) && refused(0x10, 0x600), "records that cannot be");
	check(refused(kRecords + kRecord + 0x30, 0x4FF) && refused(kRecords + kRecord + 0x30, 0xFFFFFFF0), "a mission outside");
	check(refused(kFirst + 0x1C, 0x4F0) && refused(kFirst + 0x20, 0x600) && refused(kFirst + 0x1C, 0xFFFFFFF0), "a section outside");
	check(refused(kFirst + 0x94, 0xCCCC), "another name");
	check(refused(kRecords + kRecord + 0x24, 0x4F1) && refused(kRecords + kRecord + 0x24, 0xFFFFFFF0) && refused(kRecords + kRecord + 0x2C, 65) && refused(kRecords + kRecord + 0x2C, 0xFFFFFFFF), "intel outside");
	check(refused(kIntel, 200) && refused(kIntel + 0x10, 0xFFFFFF00), "intel out of order");
	Bytes outside = good;
	put(outside, kFirst + 0x1C, 0x4F0);
	put(outside, kFirst + 0x20, 0x4F0 + 0x8C);
	check(!formats::parseMissionList(outside), "of the right size outside");
	for (std::size_t n = 0; n < 0x300; ++n) {
		check(!formats::parseMissionList(std::span(good).first(n)), "cut at " + std::to_string(n));
	}
	Bytes one(0xA0);
	put(one, 0x1C, 0x90);
	put(one, 0x94, 0x1234);
	check(formats::missionOf(one) == 0x1234u && !formats::missionOf(std::span(one).first(0x8F)) && !formats::missionOf(std::span(one).first(0x97)), "which mission");
	put(one, 0x1C, 0xFFFFFFFC);
	check(!formats::missionOf(one), "outside");
	std::mt19937 random(4);
	for (int i = 0; i < 20'000; ++i) {
		Bytes bad = good;
		for (int k = 0; k < 1 + i % 3; ++k) {
			bad[random() % 0x400] = static_cast<std::byte>(random());
		}
		(void)formats::parseMissionList(bad);
	}
	return failures == 0 ? 0 : 1;
}
