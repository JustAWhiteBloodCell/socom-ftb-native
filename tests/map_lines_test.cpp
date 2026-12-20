// Lines of a map and texts of objectives that are made here.
#include <bit>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

#include "dsl/zrdr.h"
#include "formats/map_lines.h"
#include "formats/names.h"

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
void putFloat(Bytes &out, std::size_t at, float value) { put(out, at, std::bit_cast<std::uint32_t>(value)); }

constexpr std::uint32_t kBoxes = 0x48, kTop = 0x80, kMap = 0xA0, kLines = 0x180, kPoints = 0x1C0;

// Two lines of one map.
Bytes make(std::size_t lines = 0xC4) {
	Bytes out(0x200);
	put(out, 0, kTop);
	put(out, 0x28, kBoxes);
	put(out, 0x2C, kBoxes + 0x20);
	const std::array<float, 6> box{-100, -5, -200, 900, 5, 800};
	for (std::size_t i = 0; i < 6; ++i) {
		putFloat(out, kBoxes + 8 + 4 * i, box[i]);
	}
	put(out, kTop, 1);
	put(out, kTop + 0x14, kMap);
	put(out, kMap + lines, kLines);
	put(out, kMap + lines + 4, kLines + 0x30);
	put(out, kLines, kPoints);
	put(out, kLines + 4, kPoints + 0x10);
	put(out, kLines + 0x10, 0xC002);
	put(out, kLines + 0x18, kPoints + 0x10);
	put(out, kLines + 0x1C, kPoints + 0x18);
	put(out, kLines + 0x28, 0xECA4);
	const auto point = [&](std::uint32_t at, std::uint32_t x, std::uint32_t z, std::uint32_t part) {
		put(out, at, x << 6 | z << 19);
		put(out, at + 4, part);
	};
	point(kPoints, 10, 20, 0x00);
	point(kPoints + 8, 11, 3000, 0x25);
	point(kPoints + 16, 8191, 0, 0xA0);
	return out;
}

bool near(float a, float b) { return std::abs(a - b) < 0.01f; }

}  // namespace

// Fireteam Bravo 1's maps have their lines at B4, 40 after its routes at 74.
void testFirstGame() {
	const formats::RegionsLayout first{.routes = 0x74, .regions = 0x40};
	const auto maps = formats::readLineMaps(make(0xB4), first);
	check(maps && maps->size() == 1 && (*maps)[0].lines.size() == 2 && (*maps)[0].lines[1].number == 0x65, "the first game's lines at B4");
	const auto other = formats::parseLineMaps(make(0xB4));
	check(!other || (*other)[0].lines.empty(), "not where the second game has them");
}

// FTB1's objective list, made-up: one always shown with its lines and place, a sub-objective shown by a variable.
void testObjectiveNames() {
	using formats::ZrdrNode;
	formats::Zrdr tree;
	tree.strings = {"OBJECTIVES", "NAME", "Go There", "LINE_IDS", "LOCATION", "VALVE", "V1", "Then This", "DISPLAY_VALVE", "Shows", "ISSUB_OBJECTIVE"};
	const auto text = [](std::uint32_t i) { return ZrdrNode{3, 0, i, {}}; };
	const auto list = [](std::vector<ZrdrNode> children) { return ZrdrNode{4, 0, 0, std::move(children)}; };
	const ZrdrNode first = list({text(1), list({text(2)}), text(3), list({ZrdrNode{1, 7, 0, {}}}), text(4), list({ZrdrNode{2, std::bit_cast<std::uint32_t>(12.5f), 0, {}}, ZrdrNode{2, std::bit_cast<std::uint32_t>(-3.0f), 0, {}}}), text(5), list({text(6)})});
	const ZrdrNode second = list({text(1), list({text(7)}), text(5), list({text(6)}), text(8), list({text(9)}), text(10), list({})});
	tree.top = list({text(0), list({first, second})});
	const Bytes bytes = dsl::writeZrdr(tree);
	const auto read = formats::readObjectiveNames(bytes);
	check(read && read->size() == 2, read ? "two objectives" : read.error().message);
	if (read && read->size() == 2) {
		const auto &a = (*read)[0], &b = (*read)[1];
		check(a.name == "Go There" && a.shownBy == 0 && !a.sub && a.areas == std::vector<std::uint32_t>{7} && a.at == std::array{12.5f, -3.0f}, "always shown, with its line and place");
		check(b.name == "Then This" && b.shownBy == formats::nameHash("Shows") && b.sub && b.areas.empty() && !b.at, "shown by a variable, under the first");
	}
	for (std::size_t size = 0; size < bytes.size(); size += 7) {
		(void)formats::readObjectiveNames(std::span(bytes).first(size));
	}
	check(!formats::readObjectiveNames(std::span(bytes).first(bytes.size() / 2)), "half of it is refused");
}

int main() {
	testFirstGame();
	testObjectiveNames();
	const Bytes good = make();
	const auto maps = formats::parseLineMaps(good);
	check(maps && maps->size() == 1 && (*maps)[0].lines.size() == 2, maps ? "a map" : maps.error().message);
	if (maps && maps->size() == 1 && (*maps)[0].lines.size() == 2) {
		const auto &map = (*maps)[0];
		check(map.low == std::array<float, 2>{-100, -200} && map.high == std::array<float, 2>{900, 800}, "its box");
		check(map.lines[0].type == 2 && !map.lines[0].filled && map.lines[1].type == 4 && map.lines[1].filled && map.lines[1].number == 0x65 && map.lines[0].points.size() == 2 && map.lines[1].points.size() == 1, "lines");
		const auto &p = map.lines[0].points;
		check(near(p[0][0], 0) && near(p[0][1], 0) && near(p[1][0], 15) && near(p[1][1], 29802) && near(map.lines[1].points[0][0], 81810) && near(map.lines[1].points[0][1], -190), "points");
	}
	const auto refused = [&](std::size_t at, std::uint32_t value) {
		Bytes bad = good;
		put(bad, at, value);
		return !formats::parseLineMaps(bad);
	};
	check(refused(0, 0x1F0) && refused(0x2C, kBoxes + 8) && refused(0x2C, 0x1000) && refused(kTop, 2) && refused(kTop + 0x14, 0x1F0), "headers");
	check(refused(kMap + 0xC8, kLines + 8) && refused(kMap + 0xC8, 0xFFFFFFF0) && refused(kMap + 0xC4, 0x1000), "lines outside");
	check(refused(kLines + 4, kPoints + 4) && refused(kLines + 4, 0xFFFFFFF8) && refused(kLines, 0x300), "points outside");
	check(refused(kBoxes + 8, 0x7FC00000), "a box that is none");
	Bytes shared = good;
	put(shared, kMap + 0xC8, kLines + 0x18 * 3);
	for (std::uint32_t i = 0; i < 3; ++i) {
		put(shared, kLines + 0x18 * i, 0u);
		put(shared, kLines + 0x18 * i + 4, 0x200u);
	}
	check(!formats::parseLineMaps(shared), "lines that share their points");

	Bytes story(0x600);
	constexpr std::uint32_t kObjectives = 0x100, kTasks = 0x300, kSets = 0x500;
	put(story, 0x2C, kObjectives);
	put(story, 0x30, kObjectives + 3 * 0xA0);
	put(story, 0x3C, kTasks);
	put(story, 0x40, kTasks + 2 * 0xF0);
	const auto objective = [&](std::uint32_t i, std::uint32_t flags, std::uint32_t sets, std::uint32_t count) {
		const std::uint32_t at = kObjectives + 0xA0 * i;
		put(story, at + 0x0C, 0x10 + i);
		put(story, at + 0x18, 0x20 + i);
		put(story, at + 0x44, flags);
		put(story, at + 0x48, 0x580 + 4 * i);
		put(story, at + 0x4C, 0x580 + 4 * i + (i == 1 ? 4u : 0u));
		put(story, at + 0x60, sets);
		put(story, at + 0x64, sets + 16 * count);
	};
	put(story, 0x584, 0x77u);
	objective(0, 0x40, kSets, 1);
	objective(1, 0x05, kSets + 0x10, 2);
	objective(2, 0x10, 0, 0);
	for (std::uint32_t i = 0; i < 3; ++i) {
		put(story, kSets + 0x10 * i, kSets + 0x40 + 4 * i);
		put(story, kSets + 0x10 * i + 4, kSets + 0x44 + 4 * i);
	}
	put(story, kSets + 0x44, 1);
	put(story, kTasks + 0x80, 0x30);
	put(story, kTasks + 0xF0 + 0x8C, 0x40);
	const auto texts = formats::parseObjectiveTexts(story);
	check(texts && texts->size() == 3, texts ? "three objectives" : texts.error().message);
	if (texts && texts->size() == 3) {
		const auto &t = *texts;
		check(t[0].title == 0x30 && t[0].description == 0x20 && !t[0].secondary && t[0].parts == 1, "the task's title, where it has one");
		check(t[1].title == 0x11 && t[1].description == 0x40 && t[1].secondary && t[1].parts == 2 && t[1].areas == std::vector<std::uint32_t>{0x77} && t[0].areas.empty(), "and its description, and an area");
		check(t[2].title == 0x12 && t[2].description == 0x22 && t[2].parts == 0, "no tasks");
	}
	const auto refusedStory = [&](std::size_t at, std::uint32_t value) {
		Bytes bad = story;
		put(bad, at, value);
		return !formats::parseObjectiveTexts(bad);
	};
	check(refusedStory(kObjectives + 0x3C, 0x7FC00000) && refusedStory(kObjectives + 0x40, 0x7F000000), "a place that is none");
	check(refusedStory(kObjectives + 0x4C, 0x1000) && refusedStory(kObjectives + 0x4C, 0x582), "areas outside");
	check(refusedStory(0x30, 0x1000) && refusedStory(0x30, kObjectives + 8) && refusedStory(0x40, 0x1000) && refusedStory(kObjectives + 0x64, 0x1000) &&
			  refusedStory(kObjectives + 0x64, kSets + 8) && refusedStory(kSets + 4, 0x1000), "objectives outside");
	Bytes strange = story;
	put(strange, kSets + 0x40, 77u);
	check(formats::parseObjectiveTexts(strange).has_value(), "a task that is not there");
	std::mt19937 random(8);
	for (int i = 0; i < 20'000; ++i) {
		Bytes bad = good, other = story;
		for (int k = 0; k < 1 + i % 3; ++k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
			other[random() % other.size()] = static_cast<std::byte>(random());
		}
		(void)formats::parseLineMaps(bad);
		(void)formats::parseObjectiveTexts(other);
	}
	for (std::size_t n = 0; n < 0x1D0; ++n) {
		check(!formats::parseLineMaps(std::span(good).first(n)), "cut at " + std::to_string(n));
		(void)formats::parseObjectiveTexts(std::span(story).first(n));
	}
	return failures == 0 ? 0 : 1;
}
