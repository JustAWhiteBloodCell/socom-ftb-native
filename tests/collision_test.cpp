#include <algorithm>
#include <bit>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <string>

#include "formats/collision.h"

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

constexpr std::uint32_t kHash = 0xABCD;
constexpr std::uint32_t kParent = 0x10, kWorld = 0x100, kA = 0x200, kB = 0x300, kPrototype = 0x400, kBelow = 0x500;
constexpr std::uint32_t kLists = 0x600, kFirst = 0x640, kSecond = 0x690, kEnd = 0x700;

std::vector<Part> makeParts() {
	return {{.hash = 1, .kind = 2, .textures = {}, .meshes = {}, .secondary = {}, .scrolls = {}},
			{.hash = kHash, .kind = 2, .textures = {}, .meshes = {}, .secondary = {{kParent, 0x60}}, .scrolls = {}}};
}

void list(Bytes &out, std::size_t where, std::uint32_t begin, std::uint32_t count) {
	put(out, where, begin);
	put(out, where + 4, begin + 4 * count);
}

// The world, moved by 1000 along y, has node A (10 along x, polygon 1) and node B (turned from x to z, 20 along x). B stands
// for a prototype, whose own move by 500 does not count and whose child is 3 along x and has polygon 2.
Bytes makeEntry() {
	Bytes out(kEnd);
	put(out, kParent + 0x50, kLists);
	put(out, kParent + 0x54, kLists + 4);
	put(out, kLists, kWorld);
	put(out, kLists + 4, kA);
	put(out, kLists + 8, kB);
	put(out, kLists + 12, kBelow);
	put(out, kLists + 16, kFirst);
	put(out, kLists + 20, kSecond);
	put(out, kWorld + 4, kHash);
	for (const std::uint32_t node : {kWorld, kA, kB, kPrototype, kBelow}) {
		for (std::uint32_t k = 0; k < 16; ++k) {
			putFloat(out, node + 0x10 + 4 * k, k % 5 == 0 ? 1.0f : 0.0f);
		}
	}
	putFloat(out, kWorld + 0x44, 1000);
	putFloat(out, kA + 0x40, 10);
	putFloat(out, kB + 0x40, 20);
	for (const std::uint32_t k : {0u, 10u}) {
		putFloat(out, kB + 0x10 + 4 * k, 0);
	}
	putFloat(out, kB + 0x10 + 8, 1);
	putFloat(out, kB + 0x10 + 32, -1);
	put(out, kA + 4, 0xA);
	put(out, kB + 4, 0xB);
	putFloat(out, kPrototype + 0x40, 500);
	putFloat(out, kBelow + 0x40, 3);
	list(out, kWorld + 0x50, kLists + 4, 2);
	list(out, kPrototype + 0x50, kLists + 12, 1);
	list(out, kA + 0x60, kLists + 16, 1);
	list(out, kBelow + 0x60, kLists + 20, 1);
	put(out, kB + 0x88, kPrototype);
	// A triangle of material 12, and four corners of material 255, walked through by bit 19, with other bits set around them.
	put(out, kFirst + 0xC, 3 << 2 | 12 << 10 | 5u << 27);
	put(out, kFirst + 0x14, kFirst + 0x20);
	put(out, kSecond + 0xC, 0xFFFF0003 | 4 << 2 | 63 << 10);
	put(out, kSecond + 0x14, kSecond + 0x20);
	const float triangle[] = {0, 0, 0, 1, 2, 3, 4, 5, 6}, square[] = {0, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1};
	for (std::uint32_t i = 0; i < 9; ++i) {
		putFloat(out, kFirst + 0x20 + 16 * (i / 3) + 4 * (i % 3), triangle[i]);
	}
	for (std::uint32_t i = 0; i < 12; ++i) {
		putFloat(out, kSecond + 0x20 + 16 * (i / 3) + 4 * (i % 3), square[i]);
	}
	return out;
}

void testRead() {
	const auto polygons = parseCollision(makeEntry(), makeParts());
	check(polygons && polygons->size() == 2, polygons ? "polygons" : polygons.error().message);
	if (!polygons || polygons->size() != 2) {
		return;
	}
	using Corner = std::array<float, 3>;
	const auto &a = (*polygons)[0], &b = (*polygons)[1];
	check(a.ambience == 5 && b.ambience == 31, "the record of the ambient palette, in the top five bits");
	check(a.material == 12 && a.corners == std::vector<Corner>{{10, 1000, 0}, {11, 1002, 3}, {14, 1005, 6}}, "a node's polygon");
	// 3 along the prototype's x, which B turns to z. Its z turns to -x.
	check(!a.walkedThrough && b.walkedThrough, "walked through by bit 19 of word 0C");
	check(b.material == 255 && b.corners == std::vector<Corner>{{20, 1000, 3}, {20, 1000, 4}, {19, 1000, 4}, {19, 1000, 3}}, "a prototype's polygon");

	const auto hidden = parseCollision(makeEntry(), makeParts(), {0xB});
	check(hidden && hidden->size() == 1 && hidden->front().material == 12, "hidden, with what is below it");
	const auto kept = parseCollision(makeEntry(), makeParts(), {0xB}, {0xB});
	check(kept && kept->size() == 2 && (*kept)[0].below == 0 && (*kept)[1].below == 0xB, "or kept, as what is below it");
	auto parts = makeParts();
	parts[1].hash = 5;
	const auto none = parseCollision(makeEntry(), parts);
	check(none && none->empty(), "no world");
}

// FTB1 has a floor of 11 corners, and its corners' fourth words are mostly not zero (docs/re/gameplay-collision.md).
void testManyCorners() {
	Bytes entry = makeEntry();
	const auto word = [&](std::size_t at) {
		std::uint32_t value = 0;
		for (std::size_t i = 0; i < 4; ++i) {
			value |= std::to_integer<std::uint32_t>(entry[at + i]) << (8 * i);
		}
		return value;
	};
	// Eleven corners of a flat floor, put at the end of the entry.
	put(entry, kFirst + 0xC, (word(kFirst + 0xC) & ~(0xFFu << 2)) | 11u << 2);
	const auto at = static_cast<std::uint32_t>(entry.size());
	entry.resize(at + 16 * 11);
	put(entry, kFirst + 0x14, at);
	for (std::uint32_t k = 0; k < 11; ++k) {
		putFloat(entry, at + 16 * k, static_cast<float>(k));
		put(entry, at + 16 * k + 12, 0x10001000);
	}
	const auto read = parseCollision(entry, makeParts());
	check(read && read->size() == 2 && (*read)[0].corners.size() == 11 && (*read)[0].corners[10][0] == 20 && (*read)[0].material == 12, "more corners, fourth words not zero");
	put(entry, kFirst + 0xC, 0xFFu << 2);
	const auto many = parseCollision(entry, makeParts());
	check(!many && many.error().message.contains("corners"), "255 corners do not fit");
}

void testHostile() {
	const Bytes good = makeEntry();
	const auto reject = [&](const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = parseCollision(bad, makeParts());
		check(!result && result.error().code == ErrorCode::Corrupt && result.error().message.contains(reason),
			  what + (result ? " (parsed)" : ": " + result.error().message));
	};
	reject("child outside", "node outside", [](Bytes &b) { put(b, kLists + 4, kEnd - 0xD0); });
	reject("child far outside", "node outside", [](Bytes &b) { put(b, kLists + 4, 0xFFFFFFF0); });
	reject("circle", "node tree", [](Bytes &b) { put(b, kLists + 4, kWorld); });
	reject("two parents", "node tree", [](Bytes &b) { put(b, kLists + 8, kA); });
	reject("prototype in a circle", "node tree", [](Bytes &b) { put(b, kLists + 12, kPrototype); });
	reject("prototype outside", "node outside", [](Bytes &b) { put(b, kB + 0x88, 0xFFFFFFF0); });
	reject("matrix", "node matrix", [](Bytes &b) { putFloat(b, kA + 0x1C, 1); });
	reject("no number in a matrix", "corner", [](Bytes &b) { put(b, kA + 0x10, 0x7FC00000); });
	reject("children outside", "list", [](Bytes &b) { put(b, kA + 0x54, 0xFFFFFFF0); });
	reject("polygons outside", "list", [](Bytes &b) { put(b, kA + 0x64, 0xFFFFFFF0); });
	reject("polygon outside", "polygon outside", [](Bytes &b) { put(b, kLists + 16, kEnd - 0x17); });
	reject("two corners", "corners", [](Bytes &b) { put(b, kFirst + 0xC, 2 << 2); });
	reject("corners outside", "corners", [](Bytes &b) { put(b, kFirst + 0x14, kEnd - 47); });
	reject("no number", "corner", [](Bytes &b) { put(b, kFirst + 0x20, 0x7FC00000); });
	reject("endless", "corner", [](Bytes &b) { put(b, kFirst + 0x20, 0x7F800000); });
	reject("far away", "corner", [](Bytes &b) { putFloat(b, kFirst + 0x20, 2e6f); });
	// Many polygons that are the same one, and many nodes with the same prototype.
	reject("shared polygons", "shared", [](Bytes &b) {
		const std::uint32_t at = static_cast<std::uint32_t>(b.size());
		b.resize(at + 4 * 4000);
		for (std::uint32_t i = 0; i < 4000; ++i) {
			put(b, at + 4 * i, kFirst);
		}
		list(b, kA + 0x60, at, 4000);
	});
	reject("shared prototypes", "node tree", [](Bytes &b) {
		const std::uint32_t nodes = 64, at = static_cast<std::uint32_t>(b.size());
		b.resize(at + 4 * nodes + 0xE0 * nodes);
		for (std::uint32_t i = 0; i < nodes; ++i) {
			const std::uint32_t node = at + 4 * nodes + 0xE0 * i;
			put(b, at + 4 * i, node);
			std::copy_n(b.begin() + kB, 0xD4, b.begin() + node);
		}
		list(b, kWorld + 0x50, at, nodes);
		// The prototype has a long list of children, each without anything.
		const std::uint32_t many = 64, children = static_cast<std::uint32_t>(b.size());
		b.resize(children + 4 * many + 0xE0 * many);
		for (std::uint32_t i = 0; i < many; ++i) {
			const std::uint32_t node = children + 4 * many + 0xE0 * i;
			put(b, children + 4 * i, node);
			std::copy_n(b.begin() + kWorld, 0xD4, b.begin() + node);
			list(b, node + 0x50, 0, 0);
		}
		list(b, kPrototype + 0x50, children, many);
	});
	std::mt19937 random(9);
	for (int n = 0; n < 40000; ++n) {
		Bytes bytes = good;
		for (int k = 0; k < 2; ++k) {
			bytes[0x10 + random() % (bytes.size() - 0x10)] = static_cast<std::byte>(random());
		}
		bytes.resize(random() % 8 == 0 ? random() % bytes.size() : bytes.size());
		(void)parseCollision(bytes, makeParts());
	}
}

}  // namespace

// Records 1 and 3 are walked through, by bit 0 of word 54 and bit 2 of word 58; 2 has only the other bits of word 58.
Bytes makeMaterials() {
	Bytes out(0x38 + 4 * 0x5C);
	put(out, 0x1C, 0x38);
	for (std::uint32_t i = 0; i < 4; ++i) {
		put(out, 0x28 + 4 * i, 0x38 + 0x5C * i);
	}
	put(out, 0x38 + 0x5C + 0x54, 0xFFFFFFF1);
	put(out, 0x38 + 2 * 0x5C + 0x58, 0x1B);
	put(out, 0x38 + 3 * 0x5C + 0x58, 0x1C);
	return out;
}

void testWalkedThrough() {
	const auto through = parseWalkedThrough(makeMaterials());
	check(through && *through == std::set<std::uint32_t>{1, 3}, "materials walked through");
	Bytes bad = makeMaterials();
	put(bad, 0x2C, 0x38 + 0x5D);
	check(!parseWalkedThrough(bad), "a record out of order");
	bad = makeMaterials();
	put(bad, 0x1C, 0x1000);
	check(!parseWalkedThrough(bad), "records past the end");
	const Bytes whole = makeMaterials();
	for (std::size_t size = 0; size < whole.size(); ++size) {
		check(!parseWalkedThrough(std::span(whole).first(size)), "cut short");
	}
}

int main() {
	testRead();
	testWalkedThrough();
	testManyCorners();
	testHostile();
	return failures == 0 ? 0 : 1;
}
