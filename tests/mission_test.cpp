#include <bit>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "formats/mission.h"
#include "formats/names.h"

using namespace socom;
using formats::Mission;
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
	if (bytes.size() < at + 4) {
		bytes.resize(at + 4);
	}
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void putFloat(Bytes &bytes, std::size_t at, float value) { put(bytes, at, std::bit_cast<std::uint32_t>(value)); }

void putText(Bytes &bytes, std::size_t at, const std::string &text) {
	for (std::size_t i = 0; i < text.size(); ++i) {
		bytes[at + i] = static_cast<std::byte>(text[i]);
	}
}

// Begin, end, the end again and a size, of words that come after everything that is there.
void putVector(Bytes &bytes, std::size_t at, const std::vector<std::uint32_t> &words) {
	const std::size_t begin = bytes.size();
	for (std::size_t i = 0; i < words.size(); ++i) {
		put(bytes, begin + 4 * i, words[i]);
	}
	const auto end = static_cast<std::uint32_t>(begin + 4 * words.size());
	put(bytes, at, static_cast<std::uint32_t>(begin));
	put(bytes, at + 4, end);
	put(bytes, at + 8, end);
	put(bytes, at + 12, static_cast<std::uint32_t>(4 * words.size()));
}

void putNested(Bytes &bytes, std::size_t at, const std::vector<std::vector<std::uint32_t>> &sets) {
	const std::size_t begin = bytes.size();
	bytes.resize(begin + 16 * sets.size());
	put(bytes, at, static_cast<std::uint32_t>(begin));
	put(bytes, at + 4, static_cast<std::uint32_t>(begin + 16 * sets.size()));
	for (std::size_t i = 0; i < sets.size(); ++i) {
		putVector(bytes, begin + 16 * i, sets[i]);
	}
}

constexpr std::size_t kObjective = 0x90, kTasks = kObjective + 0xA0, kArea = kTasks + 3 * 0xF0, kGroups = kArea + 0x44, kLineup = kGroups + 2 * 0x100, kKinds = kLineup + 0x18, kEnd = kKinds + 2 * 0x38;

// One objective of two sets, three tasks, one area, two groups, one line-up and two kinds.
Bytes makeMission() {
	Bytes out(kEnd);
	const std::array<std::size_t, 8> starts{0x90, kObjective, kTasks, kArea, kGroups, kLineup, kKinds, kEnd};
	for (std::size_t i = 0; i < 7; ++i) {
		put(out, 0x1C + 16 * i, static_cast<std::uint32_t>(starts[i]));
		put(out, 0x20 + 16 * i, static_cast<std::uint32_t>(starts[i + 1]));
	}
	putNested(out, kObjective + 0x60, {{0}, {1, 2}});
	putVector(out, kObjective + 0x84, {0xA1});
	put(out, kObjective + 0x30, 0xA1);
	put(out, kObjective + 0x08, 0xA8);
	put(out, kObjective, 0x40003);
	put(out, kObjective + 0x38, 0xA2);
	put(out, kObjective + 0x34, 0xA4);
	put(out, kObjective + 0x7C, 0xA3);
	put(out, kObjective + 0x80, 0xFFFB0050);  // 5 less
	put(out, kObjective + 0x44, 0x48);
	put(out, kObjective + 0x98, 0x206);
	for (std::size_t i = 0; i < 3; ++i) {
		const std::size_t task = kTasks + 0xF0 * i;
		put(out, task + 0x78, 0x7FFFE0u | static_cast<std::uint32_t>(i == 0 ? 11 : i + 1));  // the second takes, the third restrains
		put(out, task + 0xA4, 0x900 + static_cast<std::uint32_t>(i));
		put(out, task + 0x74, i == 2 ? 0x55 : 0);
		put(out, task, 0x70000u + static_cast<std::uint32_t>(i));
		put(out, task + 0x44, 0x640032);
		put(out, task + 0x6C, 0x66);
		put(out, task + 0x7C, 0x990 + static_cast<std::uint32_t>(i));
		put(out, task + 0x80, 0x9A0 + static_cast<std::uint32_t>(i));
		if (i == 0) {
			putVector(out, task + 0x54, {0x777, 0x778});
			putVector(out, task + 0xD8, {0});
		}
		put(out, task + 0x50, i == 0 ? 0xFFFF : 0xABCD0001);
		put(out, task + 0x14, i == 0 ? 0xFFFF : 0x10000u + static_cast<std::uint32_t>(i - 1));
	}
	put(out, kArea + 4, 0x10001);
	put(out, kArea + 8, 2);
	put(out, kArea + 12, 3);
	putNested(out, kArea + 0x10, {{1}, {0}});
	for (std::size_t i = 0; i < 2; ++i) {
		const std::size_t group = kGroups + 0x100 * i;
		putText(out, group + 4, i == 0 ? "first" : "a_name_of_16_abc");
		put(out, group + 0x14, 0x41414141);  // not the name's
		putVector(out, group + 0x30, {0x00020001, 0x00050004});
		putFloat(out, group + 0xFC, 50);
		for (std::size_t slot = 0; slot < 3; ++slot) {
			put(out, group + 0x40 + 0x3C * slot, 0x00020001);
			put(out, group + 0x44 + 0x3C * slot, 0x99990003);
			put(out, group + 0x74 + 0x3C * slot, 0x4BAF671);
		}
		put(out, group + 0x40 + 0x3C, 0x00010000);
		put(out, group + 0x74 + 0x3C, 0x4BAF675);
		put(out, group + 0x40 + 0x78, 0x0001FFFF);
		put(out, group + 0x74 + 0x78, 0x4BAF679);
	}
	putVector(out, kLineup + 4, {0, 1, 1, 0x00020000});
	for (std::size_t i = 0; i < 2; ++i) {
		putVector(out, kKinds + 0x38 * i + 4, {});
		putVector(out, kKinds + 0x38 * i + (i == 0 ? 0x14 : 0x24), {0x70 + static_cast<std::uint32_t>(i), 0x80});
		putVector(out, kKinds + 0x38 * i + (i == 0 ? 0x24 : 0x14), {});
	}
	return out;
}

template <typename Parse>
void hostile(const Bytes &good, const Parse &parse, const std::string &what, std::size_t needed) {
	for (std::size_t size = 0; size < good.size(); ++size) {
		const bool read = parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)));
		check(!read || size >= needed, what + " cut off at " + std::to_string(size));
	}
	std::mt19937 random(11);
	for (int i = 0; i < 20000; ++i) {
		Bytes bad = good;
		for (unsigned k = random() % 4 + 1; k > 0; --k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
		}
		(void)parse(bad);
	}
}

void testMission() {
	const Bytes good = makeMission();
	const auto read = formats::parseMission(good);
	check(read.has_value(), read ? "" : read.error().message);
	if (!read) {
		return;
	}
	using What = Mission::Slot::What;
	check(read->kinds == std::vector<std::vector<std::uint32_t>>{{0x70, 0x80}, {0x71, 0x80}}, "kinds, whichever vector they use");
	check(read->lineups.size() == 1 && read->lineups[0].size() == 2 && read->lineups[0][0].kind == 0 && read->lineups[0][0].amount.least == 1 && read->lineups[0][0].amount.more == 0 &&
			  read->lineups[0][1].kind == 1 && read->lineups[0][1].amount.least == 0 && read->lineups[0][1].amount.more == 2, "line-ups");
	check(read->groups.size() == 2 && read->groups[0].name == "first" && read->groups[1].name == "a_name_of_16_abc" && read->groups[0].height == 50, "groups");
	check(read->groups[0].cells == std::vector<std::array<std::uint16_t, 2>>{{1, 2}, {4, 5}}, "cells");
	const auto &slots = read->groups[1].slots;
	check(slots[0].what == What::Kind && slots[0].number == 1 && slots[0].amount.least == 2 && slots[0].amount.more == 3, "a slot of a kind");
	check(slots[1].what == What::Lineup && slots[1].number == 0 && slots[1].amount.least == 1, "a slot of a line-up");
	check(slots[2].what == What::Nobody, "a slot of nobody");
	check(read->areas.size() == 1 && read->areas[0].counts == std::array<std::uint32_t, 3>{1, 2, 3} && read->areas[0].groups == std::vector<std::size_t>{1, 0}, "areas");
	check(read->singles.size() == 1 && read->singles[0].size() == 2 && read->singles[0][0].group == 1 && read->singles[0][0].kind == 0 && read->singles[0][1].kind == 1, "single people, and no task of another kind");
	check(read->tasks.size() == 3 && read->tasks[0].kind == 11 && read->tasks[0].variable == 0x900 && read->tasks[0].regions == std::vector<std::uint32_t>{0x777, 0x778} && read->tasks[0].areas == std::vector<std::size_t>{0} &&
			  read->tasks[0].then == 0x66 && read->tasks[2].script == 0x55 && read->tasks[1].node == 0x991 && read->tasks[2].title == 0x9A2 && read->tasks[2].group == 1, "tasks");
	check(read->tasks[0].points == 0 && read->tasks[0].influence == 7 && read->tasks[1].points == 0x33 && read->tasks[2].points == 0x34 && read->tasks[2].influence == 0x6B, "what tasks earn, with who is taken or restrained");
	check(read->objectives[0].points == 0x50 && read->objectives[0].influence == -5, "and objectives");
	check(read->singles.size() == 1 && read->singles[0][1].task == 2, "and which of them are single people's");
	const auto flagged = [&](std::uint32_t flags, std::uint32_t more) {
		Bytes other = good;
		put(other, kObjective + 0x44, flags);
		put(other, kObjective + 0x98, more);
		putVector(other, kObjective + 0x84, {});
		return formats::parseMission(other)->objectives[0];
	};
	const Mission::Objective &o = read->objectives[0];
	check(o.amount.least == 3 && o.amount.more == 4, "how many are there");
	check(o.variable == 0xA1 && o.active == 0xA2 && o.then == 0xA3 && o.possible == 0xA4 && o.possibleFromStart && o.primary && o.last && !o.fromStart && o.after == std::vector<std::size_t>{0} && o.sets == std::vector<std::vector<std::size_t>>{{0}, {1, 2}}, "objectives");
	check(!flagged(1, 0x206).primary && !flagged(0x10, 0x206).primary && !flagged(0x40, 0x206).last, "their flags");
	check(flagged(0x10, 0x206).bonus && !flagged(1, 0x206).bonus && !o.bonus, "a bonus one");
	check(flagged(8, 0x202).fromStart && !flagged(8, 0x202).possibleFromStart && !flagged(0, 0x204).fromStart && flagged(0, 0x204).possibleFromStart && !flagged(0, 0x22E).fromStart && flagged(0, 0x20E).fromStart, "and when they are active");
	Bytes byName = good;
	putVector(byName, kObjective + 0x84, {0xA8});
	check(formats::parseMission(byName)->objectives[0].after == std::vector<std::size_t>{0}, "after one by its other name");
	putVector(byName, kObjective + 0x84, {0xA9});
	check(!formats::parseMission(byName), "after one that is not there");
	hostile(good, [](const Bytes &bytes) { return formats::parseMission(bytes).has_value(); }, "mission", kEnd + 100);

	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseMission(bad), what);
	};
	refused(0x2C, 0x80, "a section in the header");
	refused(0x30, 0xFFFFFF, "a section outside");
	refused(0x30, kObjective + 0x9C, "half an objective");
	refused(kGroups + 0x40, 0x00010002, "a kind that is not there");
	refused(kGroups + 0x40 + 0x3C, 0x00010001, "a line-up that is not there");
	Bytes low = good;
	putFloat(low, kGroups + 0xFC, std::numeric_limits<float>::lowest());
	check(formats::parseMission(low) && formats::parseMission(low)->groups[0].height == -1e5f, "as low as can be");
	refused(kGroups + 0xFC, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN()), "a height that is no number");
	refused(kTasks + 0xF0 + 0x50, 2, "a task's group that is not there");
	refused(kTasks + 0xF0 + 0x14, 2, "a task's kind that is not there");
	refused(kGroups + 0x34, 0xFFFFFF, "cells outside");
	const auto inside = [&](std::size_t vector, std::size_t word, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		const auto start = std::to_integer<std::size_t>(good[vector]) | std::to_integer<std::size_t>(good[vector + 1]) << 8;
		put(bad, start + 4 * word, value);
		check(!formats::parseMission(bad), what);
	};
	inside(kLineup + 4, 0, 2, "a line-up of a kind that is not there");
	{
		const auto sets = std::to_integer<std::size_t>(good[kArea + 0x10]) | std::to_integer<std::size_t>(good[kArea + 0x11]) << 8;
		inside(sets, 0, 2, "an area's group that is not there");
		const auto objective = std::to_integer<std::size_t>(good[kObjective + 0x60]) | std::to_integer<std::size_t>(good[kObjective + 0x61]) << 8;
		inside(objective, 0, 3, "an objective's task that is not there");
		inside(kTasks + 0xD8, 0, 1, "a task's area that is not there");
	}
	refused(kLineup + 8, 0, "a line-up that ends before it begins");
	Bytes header = good;
	put(header, 0x4C, 0x40);
	put(header, 0x50, 0x40);
	check(!formats::parseMission(header), "an empty section in the header");
	Bytes half = good;
	put(half, kLineup + 8, formats::parseMission(good) ? static_cast<std::uint32_t>(std::to_integer<std::uint32_t>(good[kLineup + 4]) | std::to_integer<std::uint32_t>(good[kLineup + 5]) << 8) + 4 : 0);
	check(!formats::parseMission(half), "half a pair of a line-up");
	// Both groups with the same cells, as many as the entry holds.
	Bytes shared = good;
	for (std::size_t i = 0; i < 2; ++i) {
		put(shared, kGroups + 0x100 * i + 0x30, 0);
		put(shared, kGroups + 0x100 * i + 0x34, static_cast<std::uint32_t>(shared.size() / 8 * 4 + 8));
	}
	check(!formats::parseMission(shared), "vectors that share their words");
	// A great many empty sets.
	Bytes empty = good;
	put(empty, kArea + 0x10, 0);
	put(empty, kArea + 0x14, 0);
	check(formats::parseMission(empty).has_value(), "an area without groups");
}

void testNamed() {
	Bytes good(0x14 + 2 * 0x1BC);
	put(good, 0, 0x14);
	put(good, 4, static_cast<std::uint32_t>(good.size()));
	for (std::size_t i = 0; i < 2; ++i) {
		const std::size_t at = 0x14 + 0x1BC * i;
		putText(good, at, i == 0 ? "one" : "a_name_that_is_32_letters_longXX");
		put(good, at + 0x24, 70 + static_cast<std::uint32_t>(i));
		putText(good, at + 0x38, i == 0 ? "there" : "");
		putFloat(good, at + 0x48, 4);
		putFloat(good, at + 0x50, -5);
		put(good, at + 0x54, 3);
		put(good, at + 0x13C, i == 0 ? 0x80100006 : 0x40000000);
	}
	const auto read = formats::parseNamed(good);
	check(read.has_value(), read ? "" : read.error().message);
	if (!read) {
		return;
	}
	check(read->size() == 2 && (*read)[0].script == 0 && (*read)[0].name == formats::nameHash("one") && (*read)[0].type == 70 && (*read)[0].place == "there" && (*read)[0].way == 3 && (*read)[0].side == 0x80100006, "a named character");
	check((*read)[1].name == formats::nameHash("a_name_that_is_32_letters_longXX") && (*read)[1].place.empty() && (*read)[1].position == std::array<float, 3>{4, 0, -5} && (*read)[1].side == 0x40000000, "another");
	hostile(good, [](const Bytes &bytes) { return formats::parseNamed(bytes).has_value(); }, "named characters", good.size());
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseNamed(bad), what);
	};
	refused(0, 0x18, "begin elsewhere");
	refused(4, 0x14 + 0x1BC + 4, "half a record");
	refused(4, 0xFFFFFFFF, "end outside");
	refused(0x14 + 0x48, 0x7FC00000, "nowhere");
}

// Two maps, the first with two regions of one name.
Bytes makeRegions() {
	Bytes out(0x400);
	put(out, 0, 0x100);
	put(out, 0x28, 0x48);
	put(out, 0x2C, 0x88);
	for (std::size_t map = 0; map < 2; ++map) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			putFloat(out, 0x50 + 0x20 * map + 4 * axis, static_cast<float>(10 * map + axis));
			putFloat(out, 0x5C + 0x20 * map + 4 * axis, 1000);
		}
	}
	put(out, 0x100, 2);
	put(out, 0x114, 0x140);
	put(out, 0x118, 0x300);
	put(out, 0x190, 0x200);
	put(out, 0x194, 0x240);
	put(out, 0x350, 0x240);
	put(out, 0x354, 0x260);
	for (std::uint32_t i = 0; i < 3; ++i) {
		const std::size_t at = 0x200 + 0x20 * i;
		put(out, at, (i == 2 ? 1u : 0u) | (5 + i) << 6 | (8000u + i) << 19);
		put(out, at + 4, (20 + i) << 16 | (10 + i));
		putText(out, at + 0x10, i == 2 ? "other" : "place");
	}
	// A route of the first map.
	put(out, 0x1C4, 0x390);
	put(out, 0x1C8, 0x3B0);
	put(out, 0x390, 0x77);
	put(out, 0x3A0, 0x3B0);
	put(out, 0x3A4, 0x3C8);
	put(out, 0x3B0, 3u << 6 | 4u << 19);
	put(out, 0x3B4, 5u | 2u << 4);
	put(out, 0x3BC, 7u << 6 | 8u << 19);
	// Places of the second map.
	put(out, 0x320, 0x3CC);
	put(out, 0x324, 0x3E8);
	put(out, 0x3CC, 9u << 6 | 11u << 19);
	putFloat(out, 0x3D0, -7);
	putText(out, 0x3D4, "there");
	put(out, 0x3E4, 0x100);
	return out;
}

void testRegions() {
	const Bytes good = makeRegions();
	const auto read = formats::parseRegions(good);
	check(read.has_value(), read ? "" : read.error().message);
	if (!read) {
		return;
	}
	check(read->maps.size() == 2 && read->maps[1].low == std::array<float, 3>{10, 11, 12} && read->maps[1].high[0] == 1000, "maps");
	check(read->regions.size() == 3 && read->regions[1].name == "place" && read->regions[1].map == 0 && read->regions[2].map == 1, "regions");
	check(read->regions[1].first == std::array<std::uint32_t, 2>{6, 8001} && read->regions[1].across == std::array<std::uint32_t, 2>{11, 21}, "where");
	hostile(good, [](const Bytes &bytes) { return formats::parseRegions(bytes).has_value(); }, "regions", 0x3E8);
	check(read->routes.size() == 1 && read->routes[0].name == 0x77 && read->routes[0].map == 0 && read->routes[0].points == std::vector<std::array<float, 2>>{{35, 44}, {70, 82}}, "routes");
	check(read->places.size() == 1 && read->places[0].name == "there" && read->places[0].map == 1 && read->places[0].position == std::array<float, 3>{105, -7, 127} && read->places[0].marked, "places");
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseRegions(bad), what);
	};
	// Fireteam Bravo 1's layout has its routes and regions 10 earlier in a map: the same moved there are read, and what is at 84
	// and 50 is not.
	Bytes older = good;
	put(older, 0x1B4, 0x390);
	put(older, 0x1B8, 0x3B0);
	put(older, 0x1C4, 0x3C9);
	put(older, 0x1C8, 0);
	for (const auto &[list, begin, end] : {std::array<std::uint32_t, 3>{0x140, 0x200, 0x240}, {0x300, 0x240, 0x260}}) {
		put(older, list + 0x40, begin);
		put(older, list + 0x44, end);
		put(older, list + 0x50, 0);
		put(older, list + 0x54, 0);
	}
	const formats::RegionsLayout firstGame{.routes = 0x74, .regions = 0x40};
	const auto first = formats::readRegions(older, firstGame);
	check(!formats::parseRegions(older) && first && first->routes == read->routes && first->places.size() == 1, "routes at 74 of a map");
	check(first && first->regions.size() == 3 && first->regions[1].first == read->regions[1].first && first->regions[2].map == 1, "and regions at 40");
	const auto elsewhere = formats::readRegions(older, {.routes = 0x74});
	check(elsewhere && elsewhere->regions.empty(), "none at 50 there");
	hostile(older, [&](const Bytes &bytes) { return formats::readRegions(bytes, firstGame).has_value(); }, "regions with routes at 74 and regions at 40", 0x3E8);
	refused(0, 0x3F0, "maps outside");
	refused(0x28, 0x4C, "boxes elsewhere");
	refused(0x2C, 0x8C, "half a box");
	refused(0x2C, 0xFFFFFF48, "boxes outside");
	refused(0x100, 3, "another number of maps");
	refused(0x118, 0x3F0, "a map outside");
	refused(0x194, 0x238, "half a region");
	refused(0x194, 0x420, "regions outside");
	refused(0x190, 0x260, "regions that end before they begin");
	refused(0x240, 0, "a region of another map");
	refused(0x50, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::infinity()), "an endless box");
	refused(0x50, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN()), "a low side that is no number");
	refused(0x60, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN()), "a box that is no number");
	refused(0x324, 0x3E4, "half a place");
	refused(0x324, 0x3CC + 28 * 9, "places outside");
	refused(0x3D0, 0x7FC00000, "a place of no height");
	refused(0x1C8, 0x3B8, "half a route");
	refused(0x1C8, 0x410, "routes outside");
	refused(0x3A4, 0x3C4, "half a point");
	refused(0x3A4, 0x420, "points outside");
	// A box that is cut off, of an entry that is whole besides.
	Bytes small(0x60);
	put(small, 0, 0x30);
	put(small, 0x28, 0x48);
	put(small, 0x2C, 0x68);
	put(small, 0x30, 1);
	check(!formats::parseRegions(small), "a box cut off");
	Bytes later = good;
	put(later, 0x28, 0x68);
	put(later, 0x100, 1);
	put(later, 0x118, 0);
	check(!formats::parseRegions(later), "boxes that begin later");
	// Both maps with regions up to the end: more than the entry holds. Numbers of both maps cannot be right, so the first is alone.
	Bytes shared = good;
	put(shared, 0x190, 0);
	put(shared, 0x194, 0x400);
	put(shared, 0x350, 0);
	put(shared, 0x354, 0x400);
	check(!formats::parseRegions(shared), "maps that share their regions");
}

}  // namespace

// The level's concealment: where word 44 says, and nothing outside or that is no number.
void testConcealment() {
	Bytes good(0x60);
	put(good, 0x44, 0x50);
	putFloat(good, 0x50, 0.55f);
	const auto read = formats::parseConcealment(good);
	check(read && *read == 0.55f, "the level's concealment");
	check(!formats::parseConcealment(Bytes(0x47)), "cut off before its word");
	Bytes outside = good;
	put(outside, 0x44, 0x5E);
	check(!formats::parseConcealment(outside), "a record outside");
	Bytes nan = good;
	putFloat(nan, 0x50, std::numeric_limits<float>::quiet_NaN());
	check(!formats::parseConcealment(nan), "no number");
	for (std::size_t size = 0; size < good.size(); ++size) {
		(void)formats::parseConcealment(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)));
	}
}

int main() {
	testConcealment();
	testMission();
	testNamed();
	testRegions();
	return failures == 0 ? 0 : 1;
}
