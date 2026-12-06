#include <algorithm>
#include <bit>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

#include "formats/actions.h"
#include "formats/level.h"
#include "formats/level_nodes.h"
#include "formats/level_regions.h"
#include "formats/names.h"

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

void put(Bytes &bytes, std::size_t at, std::uint32_t value, std::size_t size = 4) {
	for (std::size_t i = 0; i < size; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void putFloat(Bytes &bytes, std::size_t at, float value) { put(bytes, at, std::bit_cast<std::uint32_t>(value)); }

constexpr std::size_t kParent = 0x100, kWorld = 0x160, kFirst = 0x300;
constexpr std::uint32_t kHash = 0xABCD;
constexpr std::size_t kSize = 0xB00;
constexpr std::size_t kLists = 0x700, kNodes = 0x740, kNodeSize = 0xE0;

std::vector<Part> makeParts() {
	Part other{.hash = 1, .kind = 2, .textures = {}, .meshes = {{0x10, 16}}, .secondary = {{0x80, 16}}, .scrolls = {}};
	Part part{.hash = kHash, .kind = 2, .textures = {}, .meshes = {{0x20, 16}, {0x30, 16}, {0x40, 16}, {0x50, 16}}, .secondary = {{0x90, 16}, {kParent, 0x60}}, .scrolls = {}};
	return {other, part};
}

void cell(Bytes &out, std::size_t at, std::uint32_t firstMesh, std::uint32_t meshes, std::uint32_t firstPlacement, std::uint32_t placements) {
	put(out, at, firstMesh, 2);
	put(out, at + 12, placements, 2);
	put(out, at + 16, firstPlacement, 2);
	put(out, at + 20, meshes | 0x300, 2);  // the high byte means something else
}

void placement(Bytes &out, std::size_t at, std::uint32_t mesh, float x) {
	for (std::size_t i = 0; i < 16; ++i) {
		putFloat(out, at + 4 * i, i % 5 == 0 ? 1.0f : 0.0f);
	}
	putFloat(out, at + 4, 0.5f);
	putFloat(out, at + 0x30, x);
	put(out, at + 0x40, mesh);
	put(out, at + 0x44, 0x80112233);
	// The rest of the word is whatever was there.
	put(out, at + 0x4C, mesh == 0x40 ? 0x3F800005 : 0x00000419);
}

// Region 1: two cells with meshes 0x20 and 0x30, and placements of 0x40. Region 2: only placements. Region 3: only a mesh.
Bytes makeEntry() {
	Bytes out(kSize);
	put(out, kParent + 0x50, 0xF0);
	put(out, kParent + 0x54, 0xF4);
	put(out, 0xF0, kWorld);
	put(out, kWorld + 4, kHash);
	put(out, kWorld + 0x154, 64);
	put(out, kWorld + 0x158, 3);
	// Region 1: cells 40-88, list 88-90, placements 90-1B0 (three).
	put(out, kWorld + 0x160, kFirst - kWorld);
	put(out, kFirst + 0x20, 0x40);
	put(out, kFirst + 0x24, 0x88);
	put(out, kFirst + 0x28, 0x90);
	cell(out, kFirst + 0x40, 0, 1, 0, 2);
	cell(out, kFirst + 0x58, 9, 0, 9, 0);  // starts of empty ranges mean nothing
	cell(out, kFirst + 0x70, 1, 1, 2, 1);
	// The first cell has the two others below it.
	put(out, kFirst + 0x40 + 6, 1, 2);
	put(out, kFirst + 0x40 + 10, 2, 2);
	put(out, kFirst, 0x1F070004);
	put(out, kFirst + 0x88, 0x20);
	put(out, kFirst + 0x8C, 0x30);
	for (std::size_t i = 0; i < 3; ++i) {
		placement(out, kFirst + 0x90 + 0x60 * i, 0x40, static_cast<float>(i) + 1);
	}
	// Region 2: one cell 40-58, padding, one placement at 60.
	const std::size_t second = kFirst + 0x1B0;
	put(out, kWorld + 0x164, static_cast<std::uint32_t>(second - kWorld));
	put(out, second + 0x20, 0x40);
	put(out, second + 0x28, 0x60);
	cell(out, second + 0x40, 0, 0, 0, 1);
	placement(out, second + 0x60, 0x50, 7);
	// Region 3: one cell, one mesh.
	const std::size_t third = second + 0xC0;
	put(out, kWorld + 0x168, static_cast<std::uint32_t>(third - kWorld));
	put(out, third + 0x20, 0x40);
	put(out, third + 0x24, 0x58);
	cell(out, third + 0x40, 0, 1, 0, 0);
	put(out, third + 0x58, 0x50);
	// Nodes: 0 and 3 below the world, 1 and 2 below 0. Moves add up; 1 has mesh 0x30, 2 (hidden) and 3 have 0x40.
	const auto at = [](std::size_t n) { return static_cast<std::uint32_t>(n); };
	const auto node = [](std::size_t i) { return static_cast<std::uint32_t>(kNodes + kNodeSize * i); };
	const auto list = [&](std::size_t where, std::size_t first, std::size_t count) {
		put(out, where, at(kLists + 4 * first));
		put(out, where + 4, at(kLists + 4 * (first + count)));
	};
	const std::uint32_t words[] = {node(0), node(3), node(1), node(2), 0x30, 0x40};
	for (std::size_t i = 0; i < 6; ++i) {
		put(out, kLists + 4 * i, words[i]);
	}
	list(kWorld + 0x50, 0, 2);
	for (std::size_t i = 0; i < 4; ++i) {
		for (std::size_t k = 0; k < 16; ++k) {
			putFloat(out, node(i) + 0x10 + 4 * k, k % 5 == 0 ? 1.0f : 0.0f);
		}
		putFloat(out, node(i) + 0x40, static_cast<float>(i + 1));
		put(out, node(i) + 0x98, i == 2 ? 0x504440 : 0x504441);
		put(out, node(i) + 0xD0, 0xFF000000 | at(i));
		list(node(i) + 0x50, i == 0 ? 2 : 0, i == 0 ? 2 : 0);
		list(node(i) + 0x9C, i == 1 ? 4 : 5, i == 0 ? 0 : 1);
	}
	// Node 0 turns x to z.
	for (const std::size_t k : {std::size_t{0}, std::size_t{10}}) {
		putFloat(out, node(0) + 0x10 + 4 * k, 0);
	}
	putFloat(out, node(0) + 0x10 + 8, 1);
	putFloat(out, node(0) + 0x10 + 32, -1);
	return out;
}

constexpr std::size_t kSecond = kFirst + 0x1B0, kThird = kSecond + 0xC0;

void testLevel() {
	const Bytes entry = makeEntry();
	const auto level = parseLevel(entry, makeParts());
	check(level && *level, level ? "no world" : level.error().message);
	if (!level || !*level) {
		return;
	}
	check((*level)->part == 1 && (*level)->regions == 3, "world");
	// FTB2's reader is the parser: the same level, and the same refusals.
	const LevelRegions regions;
	const LevelReader &reader = regions;
	const auto read = reader.read(entry, makeParts(), {}, {});
	check(reader.layout() == "level-regions" && read && *read && (*read)->order == (*level)->order && (*read)->placements.size() == (*level)->placements.size() &&
			  (*read)->objects.size() == (*level)->objects.size() && (*read)->places == (*level)->places,
		  "LevelRegions reads as parseLevel");
	const auto cut = reader.read(std::span(entry).first(entry.size() / 2), makeParts(), {}, {});
	const auto cutParsed = parseLevel(std::span(entry).first(entry.size() / 2), makeParts());
	check(cut.has_value() == cutParsed.has_value() && (cut || cut.error().message == cutParsed.error().message), "LevelRegions refuses as parseLevel");
	const std::vector<Step> order{{false, 0}, {false, 1}, {true, 2}, {true, 0}, {true, 1}, {true, 3}, {false, 2}};
	check((*level)->order == order && (*level)->far == 5, "order");
	check((*level)->earlyObjects.empty(), "no early objects");
	check((*level)->meshes == std::vector<std::size_t>{0x20, 0x30, 0x50}, "meshes");
	const auto &p = (*level)->placements;
	check(p.size() == 4 && p[0].mesh == 0x40 && p[3].mesh == 0x50, "placements");
	check(p.size() == 4 && p[2].matrix[12] == 3 && p[3].matrix[12] == 7 && p[0].matrix[1] == 0.5f && p[0].matrix[15] == 1, "matrix");
	const auto &o = (*level)->objects;
	check(o.size() == 2 && (*level)->hidden == 1 && o[0].mesh == 0x30 && o[1].mesh == 0x40, "objects");
	// Node 1 is at x 2 of node 0, which turns that to z and stands at x 1.
	check(o.size() == 2 && o[0].matrix[12] == 1 && o[0].matrix[14] == 2 && o[0].matrix[2] == 1 && o[0].matrix[8] == -1 && o[0].matrix[15] == 1, "parents");
	check(o.size() == 2 && o[1].matrix[12] == 4 && o[1].matrix[14] == 0 && o[0].color == std::array<std::uint8_t, 4>{0, 0, 1, 255}, "object without a parent");
	check(p.size() == 4 && p[0].color == std::array<std::uint8_t, 4>{0x11, 0x22, 0x33, 0x80}, "color");
	check(p.size() == 4 && p[0].cut && p[2].cut && !p[3].cut && !o[0].cut, "which pixels are drawn");
}

// Grandchildren: two of node 1, and one of the hidden node 2 that is itself shown.
void testGrandchildren() {
	Bytes entry = makeEntry();
	const std::size_t first = entry.size();
	const auto add = [&](std::size_t above, std::uint32_t x, std::size_t listAt) {
		const std::size_t node = entry.size();
		entry.resize(node + kNodeSize);
		std::copy_n(entry.begin() + static_cast<std::ptrdiff_t>(kNodes + kNodeSize * 3), kNodeSize, entry.begin() + static_cast<std::ptrdiff_t>(node));
		putFloat(entry, node + 0x40, static_cast<float>(x));
		put(entry, kLists + listAt, static_cast<std::uint32_t>(node));
		if (entry[above + 0x54] == entry[above + 0x50]) {
			put(entry, above + 0x50, static_cast<std::uint32_t>(kLists + listAt));
		}
		put(entry, above + 0x54, static_cast<std::uint32_t>(kLists + listAt + 4));
	};
	add(kNodes + kNodeSize, 10, 0x18);
	add(kNodes + kNodeSize, 20, 0x1C);
	add(kNodes + kNodeSize * 2, 30, 0x20);
	const auto level = parseLevel(entry, makeParts());
	check(level && *level, level ? "no world" : level.error().message);
	if (!level || !*level) {
		return;
	}
	const auto &o = (*level)->objects;
	check((*level)->hidden == 2 && o.size() == 4 && first != entry.size(), "below a hidden node");
	// Under node 0, which turns x to z and is at x 1, and node 1 at its x 2.
	check(o.size() == 4 && o[1].matrix[14] == 12 && o[1].matrix[12] == 1 && o[2].matrix[14] == 22 && o[3].matrix[12] == 4, "order, and all parents");
}

// A child of a child: steps are from the cell that has them.
void testNested() {
	Bytes entry = makeEntry();
	put(entry, kFirst + 0x40 + 10, 0, 2);
	put(entry, kFirst + 0x58 + 4, 1, 2);
	const auto level = parseLevel(entry, makeParts());
	const std::vector<Step> order{{false, 0}, {false, 1}, {true, 2}, {true, 0}, {true, 1}, {true, 3}, {false, 2}};
	check(level && *level && (*level)->order == order, "nested cells");
}

void testEarly() {
	// The world lists node 0 to be drawn early; node 1 is below it. Node 3 is not listed.
	Bytes entry = makeEntry();
	put(entry, kWorld + 0x110, kLists);
	put(entry, kWorld + 0x114, kLists + 4);
	const auto level = parseLevel(entry, makeParts());
	check(level && *level && (*level)->earlyObjects.size() == 1 && (*level)->earlyObjects[0].mesh == 0x30 && (*level)->objects.size() == 1 &&
			  (*level)->objects[0].mesh == 0x40, "early objects");
	put(entry, kWorld + 0x114, 0xFFFFFFF0);
	check(!parseLevel(entry, makeParts()), "a bad list of early objects");
	Bytes none = makeEntry();
	put(none, kFirst, 0);
	const auto near = parseLevel(none, makeParts());
	check(near && *near && (*near)->far == 0, "no region comes first");
}

void testHide() {
	Bytes entry = makeEntry();
	put(entry, kNodes + 4, 0x111);
	put(entry, kNodes + kNodeSize * 3 + 4, 0x333);
	const auto hide = [&](const std::set<std::uint32_t> &hashes, std::size_t shown, std::size_t hidden) {
		const auto level = parseLevel(entry, makeParts(), hashes);
		return level && *level && (*level)->objects.size() == shown && (*level)->hidden == hidden;
	};
	check(hide({}, 2, 1) && hide({0x999}, 2, 1), "nothing to hide");
	const auto marked = parseLevel(entry, makeParts(), {}, {0x111});
	check(marked && *marked && std::ranges::count((*marked)->objects, 0x111u, &Placement::below) == 1 && std::ranges::count((*marked)->objects, 0u, &Placement::below) == 1, "what is below a node that is asked for");
	check(marked && *marked && (*marked)->apart.size() == 1 && (*marked)->apart.at(0x111).above == 0 && (*marked)->apart.at(0x111).shown && (*marked)->apart.at(0x111).frame.at[0] == 1 && (*marked)->apart.at(0x111).alone && (*marked)->apart.at(0x111).frame.x == std::array<float, 3>{0, 0, 1} && (*marked)->apart.at(0x111).parent == Frame{}, "and it itself");
	// As a part of what it is below, which must be asked for too.
	put(entry, kNodes + kNodeSize + 4, 0x222);
	const std::uint32_t part = partOf(0x111, 0x222);
	const auto parts = parseLevel(entry, makeParts(), {}, {0x111, part}), lone = parseLevel(entry, makeParts(), {}, {part});
	check(part != partOf(0x222, 0x111) && parts && *parts && (*parts)->apart.size() == 2 && (*parts)->apart.contains(part) && (*parts)->apart.at(part).above == 0x111 && lone && *lone && (*lone)->apart.empty(), "a part");
	put(entry, kNodes + kNodeSize + 4, 0);
	const auto kept = parseLevel(entry, makeParts(), {0x111, 0x333}, {0x111, 0x333});
	check(kept && *kept && (*kept)->objects.size() == 2 && (*kept)->apart.size() == 2 && !(*kept)->apart.at(0x111).shown && !(*kept)->apart.at(0x333).shown, "those that are asked for are there though they are hidden");
	const auto level = parseLevel(entry, makeParts(), {0x111});
	check(level && *level && (*level)->places.contains(0x111) && (*level)->places.contains(0x333) && (*level)->places.at(0x333)[0] == 4 && (*level)->places.at(0x111)[0] == 1, "where nodes are, hidden or not");
	check(hide({0x333}, 1, 2), "one node");
	check(hide({0x111}, 1, 2), "a parent and what is below");
	check(hide({0x111, 0x333}, 0, 3), "both");
}

void testActions() {
	// Records: hidden; shown; with another node later; hidden without a name; another node that is the first.
	const std::uint32_t words[5][4] = {{1, 0, 0, 0x29000000}, {2, 0, 0, 0x21000001}, {3, 3, 4, 0x21000002}, {0, 0, 0, 0x29000003}, {5, 5, 5, 0x21000004}};
	Bytes good(0x14 + 20 + 500);
	put(good, 0, 0x14);
	put(good, 4, 0x28);
	put(good, 8, 0x28);
	for (std::uint32_t i = 0; i < 5; ++i) {
		const std::uint32_t at = 0x28 + 100 * i;
		put(good, 0x14 + 4 * i, at);
		for (std::size_t k = 0; k < 3; ++k) {
			put(good, at + 8 + 4 * k, words[i][k]);
		}
		put(good, at + 0x58, words[i][3]);
	}
	check(parseUsables(good) && parseUsables(good)->empty(), "nothing can be used");
	Bytes one = good;
	put(one, 0x28 + 0x14, 7);
	put(one, 0x28 + 0x24, 8);
	put(one, 0x28 + 0x3C, 0x401F2);
	put(one, 0x28 + 0x5C, 9);
	constexpr std::uint32_t kSeenNode = 12;
	put(one, 0x28 + 0xC, kSeenNode);
	constexpr std::uint32_t kMate = 0x200000;
	put(one, 0x28 + 0x4C, kMate);
	const auto usables = parseUsables(one);
	check(usables && *usables == std::vector<Usable>{{1, 7, 2, 0, 0, 8, true, 9, kSeenNode, kMate}}, "what can be used");
	put(one, 0x28 + 0x3C, 0x1F2);
	check(parseUsables(one) == std::vector<Usable>{{1, 7, 2, 0, 0, 8, false, 9, kSeenNode, kMate}}, "without a satchel");
	const auto hidden = parseHiddenAtStart(good);
	check(hidden && *hidden == std::set<std::uint32_t>{1, 4}, "hidden at start");
	const auto reject = [&](const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = parseHiddenAtStart(bad);
		check(!result && result.error().code == ErrorCode::Corrupt && result.error().message.contains(reason), "actions " + what);
	};
	reject("short", "header", [](Bytes &b) { b.resize(0x13); });
	reject("start", "list", [](Bytes &b) { put(b, 0, 0x18); });
	reject("end twice", "list", [](Bytes &b) { put(b, 8, 0x2C); });
	for (const std::uint32_t end : {0x10u, 0x29u, 0xFFFFFFFCu}) {
		reject("end", "list", [&](Bytes &b) {
			put(b, 4, end);
			put(b, 8, end);
		});
	}
	reject("cut", "record count", [](Bytes &b) { b.pop_back(); });
	reject("a byte long", "record count", [](Bytes &b) { b.push_back(std::byte{0}); });
	reject("one record short", "record count", [](Bytes &b) { b.resize(b.size() - 100); });
	reject("position", "record position", [](Bytes &b) { put(b, 0x18, 0x28); });
	// FTB1's records: 116 bytes, their words elsewhere, the text itself in place of its hash.
	Bytes first(0x14 + 8 + 2 * 116);
	put(first, 0, 0x14);
	put(first, 4, 0x1C);
	put(first, 8, 0x1C);
	for (std::uint32_t i = 0; i < 2; ++i) {
		put(first, 0x14 + 4 * i, 0x1C + 116 * i);
	}
	put(first, 0x1C + 8, 1);
	put(first, 0x1C + 0x20, 7);
	put(first, 0x1C + 0x24, 8);
	put(first, 0x1C + 0x34, 0x0102BEEF);
	putFloat(first, 0x1C + 0x3C, 30);
	putFloat(first, 0x1C + 0x40, -1);
	put(first, 0x1C + 0x44, kMate);
	put(first, 0x1C + 0x50, 0x09000000);
	put(first, 0x1C + 0x54, 0x20455355);
	put(first, 0x1C + 116 + 8, 2);
	const auto firsts = parseUsables(first);
	check(firsts && *firsts == std::vector<Usable>{{1, 7, 2, 30, -1, 8, false, 0, 0, kMate}}, "what can be used, of 116 bytes");
	const auto firstHidden = parseHiddenAtStart(first);
	check(firstHidden && *firstHidden == std::set<std::uint32_t>{1}, "hidden at start, of 116 bytes");
	Bytes shortFirst = first;
	shortFirst.resize(shortFirst.size() - 16);
	check(!parseUsables(shortFirst), "116-byte records cut");
	Bytes none(0x14);
	put(none, 0, 0x14);
	put(none, 4, 0x14);
	put(none, 8, 0x14);
	const auto empty = parseHiddenAtStart(none);
	check(empty && empty->empty(), "no actions");
	std::mt19937 random(9);
	for (int n = 0; n < 20000; ++n) {
		Bytes bytes = good;
		bytes[random() % 0x40] = static_cast<std::byte>(random());
		bytes.resize(random() % 4 == 0 ? random() % bytes.size() : bytes.size());
		(void)parseHiddenAtStart(bytes);
		(void)parseUsables(bytes);
	}
}

void testNone() {
	const auto none = [](const std::string &what, const std::function<void(Bytes &)> &change) {
		Bytes entry = makeEntry();
		change(entry);
		const auto level = parseLevel(entry, makeParts());
		check(level && !*level, what);
	};
	none("no child", [](Bytes &b) { put(b, kParent + 0x54, 0xF0); });
	none("two children", [](Bytes &b) { put(b, kParent + 0x54, 0xF8); });
	none("children outside", [](Bytes &b) {
		put(b, kParent + 0x50, 0xFFFFFFF0);
		put(b, kParent + 0x54, 0xFFFFFFF4);
	});
	none("child outside", [](Bytes &b) { put(b, 0xF0, kSize - 4); });
	none("another hash", [](Bytes &b) { put(b, kWorld + 4, 5); });
	auto parts = makeParts();
	for (Part &part : parts) {
		part.secondary.clear();
	}
	const auto level = parseLevel(makeEntry(), parts);
	check(level && !*level, "no second table");
	const auto empty = parseLevel({}, {});
	check(empty && !*empty, "no parts");
	parts = makeParts();
	parts[1].secondary.back().offset = kSize - 8;
	check(parseLevel(makeEntry(), parts).has_value(), "parent at the end");
}

void testRejects() {
	const auto reject = [](const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
		Bytes entry = makeEntry();
		damage(entry);
		const auto level = parseLevel(entry, makeParts());
		check(!level && level.error().code == ErrorCode::Corrupt && level.error().message.contains(reason),
			  what + (level ? " (parsed)" : ": " + level.error().message));
	};
	reject("count", "region count", [](Bytes &b) { put(b, kWorld + 0x158, 65); });
	reject("descending", "region order", [](Bytes &b) { put(b, kWorld + 0x164, kFirst - kWorld); });
	reject("unaligned", "region order", [](Bytes &b) { put(b, kWorld + 0x160, kFirst - kWorld + 4); });
	reject("outside", "region order", [](Bytes &b) { put(b, kWorld + 0x168, kSize - kWorld); });
	reject("far outside", "region order", [](Bytes &b) { put(b, kWorld + 0x168, 0xFFFFFFF0); });
	reject("no room for a header", "outside its place", [](Bytes &b) { put(b, kWorld + 0x168, kSize - 0x10 - kWorld); });
	reject("cells elsewhere", "region layout", [](Bytes &b) { put(b, kFirst + 0x20, 0x44); });
	reject("cells past the region", "region layout", [](Bytes &b) { put(b, kFirst + 0x24, 0x1C0); });
	reject("cells before the header", "region layout", [](Bytes &b) { put(b, kFirst + 0x24, 0x3C); });
	reject("nothing", "region layout", [](Bytes &b) { put(b, kThird + 0x24, 0); });
	reject("child past the end", "cell tree", [](Bytes &b) { put(b, kFirst + 0x40 + 10, 3, 2); });
	reject("a cell without a parent", "cell tree", [](Bytes &b) { put(b, kFirst + 0x40 + 10, 0, 2); });
	reject("a cell twice", "cell tree", [](Bytes &b) { put(b, kFirst + 0x40 + 10, 1, 2); });
	reject("children out of order", "cell tree", [](Bytes &b) { put(b, kFirst + 0x40 + 6, 2, 2); put(b, kFirst + 0x40 + 10, 1, 2); });
	reject("two parents of a cell", "cell tree", [](Bytes &b) { put(b, kFirst + 0x58 + 4, 1, 2); });
	reject("mesh range", "cell ranges", [](Bytes &b) { put(b, kFirst + 0x70, 0, 2); });
	reject("placement range", "cell ranges", [](Bytes &b) { put(b, kFirst + 0x70 + 16, 1, 2); });
	reject("list of no meshes", "mesh list position", [](Bytes &b) { put(b, kThird + 0x40 + 20, 0, 2); });
	reject("list off the cells", "mesh list position", [](Bytes &b) { put(b, kFirst + 0x24, 0x8C); });
	reject("placements off the list", "placement position", [](Bytes &b) { put(b, kFirst + 0x28, 0xA0); });
	reject("placements of none", "placement position", [](Bytes &b) { put(b, kThird + 0x28, 0x60); });
	reject("no placements", "placement position", [](Bytes &b) { put(b, kFirst + 0x28, 0); });
	reject("one placement too many", "outside its place", [](Bytes &b) { put(b, kFirst + 0x70 + 12, 2, 2); });
	reject("too many meshes", "", [](Bytes &b) { put(b, kThird + 0x40 + 20, 0xFF, 2); });
	reject("no mesh", "not a mesh", [](Bytes &b) { put(b, kFirst + 0x8C, 0x24); });
	reject("mesh of another part", "not a mesh", [](Bytes &b) { put(b, kFirst + 0x8C, 0x10); });
	reject("placed no mesh", "not a mesh", [](Bytes &b) { put(b, kSecond + 0xA0, 0); });
	for (const std::size_t at : {std::size_t{12}, std::size_t{28}, std::size_t{44}, std::size_t{60}}) {
		reject("matrix", "placement matrix", [&](Bytes &b) { putFloat(b, kSecond + 0x60 + at, 2); });
	}
	const std::size_t node1 = kNodes + kNodeSize, node3 = kNodes + 3 * kNodeSize;
	reject("node outside", "node outside", [](Bytes &b) { put(b, kLists + 4, kSize - 0xD0); });
	reject("node unaligned", "node outside", [](Bytes &b) { put(b, kLists + 4, kNodes + 4); });
	reject("node twice", "node tree", [](Bytes &b) { put(b, kLists + 4, kNodes); });
	reject("two parents", "node tree", [](Bytes &b) { put(b, kLists + 4, kNodes + kNodeSize); });
	reject("circle", "node tree", [](Bytes &b) { put(b, kLists + 12, kNodes); });
	reject("its own world", "node tree", [](Bytes &b) { put(b, kLists + 4, kWorld); });
	reject("node matrix", "node matrix", [&](Bytes &b) { putFloat(b, node3 + 0x4C, 2); });
	reject("child list", "list of a node", [&](Bytes &b) { put(b, node1 + 0x54, 0xFFFFFFF0); });
	reject("child list backwards", "list of a node", [&](Bytes &b) { put(b, node1 + 0x50, kLists + 8); });
	reject("child list uneven", "list of a node", [&](Bytes &b) { put(b, node1 + 0x54, kLists + 2); });
	reject("mesh list", "list of a node", [&](Bytes &b) { put(b, node1 + 0xA0, 0xFFFFFFF0); });
	reject("world's list", "list of a node", [](Bytes &b) { put(b, kWorld + 0x54, 0xFFFFFFF0); });
	reject("no mesh of a node", "not a mesh", [](Bytes &b) { put(b, kLists + 16, 0x34); });
	Bytes deep = makeEntry();
	for (std::size_t i = 0; i < 70; ++i) {
		const std::size_t node = deep.size();
		deep.resize(node + kNodeSize);
		std::copy_n(deep.begin() + static_cast<std::ptrdiff_t>(node3), kNodeSize, deep.begin() + static_cast<std::ptrdiff_t>(node));
		const std::size_t above = i == 0 ? node3 : node - kNodeSize;
		put(deep, node + 0x50, 0);
		put(deep, node + 0x54, 0);
		put(deep, node + 0xDC, static_cast<std::uint32_t>(node));
		put(deep, above + 0x50, static_cast<std::uint32_t>(node + 0xDC));
		put(deep, above + 0x54, static_cast<std::uint32_t>(node + 0xE0));
		if (i == 60 || i == 69) {
			const auto chain = parseLevel(deep, makeParts());
			check(chain.has_value() == (i == 60), "depth " + std::to_string(i));
		}
	}
	auto parts = makeParts();
	parts.push_back(parts[1]);
	const auto two = parseLevel(makeEntry(), parts);
	check(!two && two.error().message.contains("two worlds"), "two worlds");
	// The last node, and without nodes the last region, reach exactly to the end.
	Bytes tight = makeEntry();
	tight.resize(node3 + 0xD4);
	check(parseLevel(tight, makeParts()).has_value(), "the last node just fits");
	tight.resize(node3 + 0xD3);
	const auto half = parseLevel(tight, makeParts());
	check(!half && half.error().message.contains("node outside"), "one byte of a node short");
	put(tight, kWorld + 0x50, 0);
	put(tight, kWorld + 0x54, 0);
	tight.resize(kThird + 0x5C);
	check(parseLevel(tight, makeParts()).has_value(), "the last region just fits");
	tight.resize(kThird + 0x5B);
	const auto cut = parseLevel(tight, makeParts());
	check(!cut && cut.error().message.contains("outside its place"), "one byte of a region short");
}

// A world of nodes alone, as Fireteam Bravo 1's: the same nodes as parseLevel finds, and nothing of regions, even where
// the region count is nonsense, as FTB1's word is.
void testNodes() {
	const Bytes entry = makeEntry();
	const auto parts = makeParts();
	const auto full = parseLevel(entry, parts);
	const LevelNodes nodes;
	const LevelReader &reader = nodes;
	const auto level = reader.read(entry, parts, {}, {});
	check(reader.layout() == "level-nodes" && level && *level, level ? "nodes: no world" : "nodes: " + level.error().message);
	if (!level || !*level || !full || !*full) {
		return;
	}
	check((*level)->part == (*full)->part && (*level)->regions == 0 && (*level)->order.empty() && (*level)->meshes.empty() && (*level)->placements.empty() &&
			  (*level)->far == 0,
		  "nothing of regions");
	check((*level)->objects.size() == (*full)->objects.size() && (*level)->earlyObjects.size() == (*full)->earlyObjects.size() && (*level)->places == (*full)->places &&
			  (*level)->hidden == (*full)->hidden && !(*level)->objects.empty(),
		  "the same nodes as with regions");
	const auto white = [](const Placement &o) { return o.color == std::array<std::uint8_t, 4>{255, 255, 255, 255}; };
	check(std::ranges::all_of((*level)->objects, white) && std::ranges::all_of((*level)->earlyObjects, white) && !std::ranges::all_of((*full)->objects, white),
		  "its nodes have no color, where those with regions have");

	Bytes nonsense = entry;
	const auto world = findWorld(nonsense, parts[(*full)->part]);
	check(world.has_value(), "the fixture's world");
	if (world) {
		for (std::size_t k = 0; k < 4; ++k) {
			nonsense[*world + 0x158 + k] = std::byte{0x08};
		}
		const auto refused = parseLevel(nonsense, parts);
		const auto read = reader.read(nonsense, parts, {}, {});
		check(!refused && read && *read && (*read)->objects.size() == (*full)->objects.size(), "a region count that is nonsense: refused with regions, read without");
	}
	const auto hidden = reader.read(entry, parts, {0x111}, {});
	const auto alsoHidden = parseLevel(entry, parts, {0x111});
	check(hidden && *hidden && alsoHidden && *alsoHidden && (*hidden)->hidden == (*alsoHidden)->hidden && (*hidden)->objects.size() == (*alsoHidden)->objects.size(),
		  "hiding as with regions");
	const auto none = reader.read({}, {}, {}, {});
	check(none && !*none, "no world, no level");
}

void testDamage() {
	std::mt19937 random(5);
	const Bytes good = makeEntry();
	const auto parts = makeParts();
	for (std::size_t size = 0; size < good.size(); ++size) {
		(void)parseLevel(std::span(good).first(size), parts);
		(void)parseLevelNodes(std::span(good).first(size), parts);
	}
	for (int n = 0; n < 60000; ++n) {
		Bytes bytes = good;
		for (int k = 0; k < 2; ++k) {
			bytes[0xF0 + random() % (bytes.size() - 0xF0)] = static_cast<std::byte>(random());
		}
		if (const auto level = parseLevel(bytes, parts); level && *level) {
			for (const Placement &p : (*level)->placements) {
				check(p.mesh >= 0x20 && p.mesh <= 0x50, "a mesh of the part");
			}
		}
		if (const auto level = parseLevelNodes(bytes, parts); level && *level) {
			for (const Placement &p : (*level)->objects) {
				check(p.mesh >= 0x20 && p.mesh <= 0x50, "a node's mesh of the part");
			}
		}
	}
}

}  // namespace

int main() {
	testLevel();
	testNodes();
	testGrandchildren();
	testNested();
	testEarly();
	testHide();
	testActions();
	testNone();
	testRejects();
	testDamage();
	return failures == 0 ? 0 : 1;
}
