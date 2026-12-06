#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>

#include "formats/characters.h"
#include "formats/script.h"

using namespace socom;
using formats::node::Matrix;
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

void put(Bytes &bytes, std::size_t at, std::uint32_t value, std::size_t size = 4) {
	if (bytes.size() < at + size) {
		bytes.resize(at + size);
	}
	for (std::size_t i = 0; i < size; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void putFloats(Bytes &bytes, std::size_t at, std::initializer_list<float> values) {
	for (const float value : values) {
		put(bytes, at, std::bit_cast<std::uint32_t>(value));
		at += 4;
	}
}

// A vector at a place, whose words are at another.
void putVector(Bytes &bytes, std::size_t at, std::size_t words, std::initializer_list<std::uint32_t> values) {
	const auto end = static_cast<std::uint32_t>(words + 4 * values.size());
	put(bytes, at, static_cast<std::uint32_t>(words));
	put(bytes, at + 4, end);
	put(bytes, at + 8, end);
	put(bytes, at + 16, static_cast<std::uint32_t>(at));
	std::size_t word = words;
	for (const std::uint32_t value : values) {
		put(bytes, word, value);
		word += 4;
	}
}

constexpr std::size_t kTypes = 0x400, kGear = 0xE00, kMounts = 0x1000, kLists = 0x1400;

// Two characters, two pieces of gear and two mounts.
Bytes makeCharacters() {
	Bytes out(kLists + 0x100);
	putVector(out, 0x24, 0x80, {kTypes, kTypes + 0x4D4});
	putVector(out, 0x38, 0x90, {kGear, kGear + 0x24});
	put(out, 0x60, kMounts);
	put(out, 0x64, 2);
	for (std::uint32_t i = 0; i < 2; ++i) {
		const std::size_t type = kTypes + 0x4D4 * i, gear = kGear + 0x24 * i, mount = kMounts + 0x128 * i;
		put(out, type, 0xA0 + i);
		put(out, type + 4, 0xB0 + i);
		putFloats(out, type + 0x40C, {7, 8, 9, 140, 10, 11.0f + static_cast<float>(i), 1, 2, 3, 14, 4, 5});
		putFloats(out, type + 0x3B8, {0.5f + 0.5f * static_cast<float>(i)});
		put(out, gear + 0xC, 0xC0 + i);
		put(out, gear + 0x10, 0xD0 + i);
		put(out, gear + 0x14, 0xE0 + i);
		put(out, gear + 0x20, static_cast<std::uint32_t>(gear));
		put(out, mount, 0xE0 + i);
		put(out, mount + 4, 1);
		put(out, mount + 0xC, 0xF0 + i);
		putFloats(out, mount + 0x10, {1, 2, 3.0f + static_cast<float>(i), 0.5f, -0.25f, 1.5f});
	}
	putVector(out, kTypes + 0x2D8, kLists, {1, 2, 3, 4});
	putVector(out, kTypes + 0x300, kLists + 0x20, {0x55, 0x66, 0x77});
	putVector(out, kTypes + 0x32C, kLists + 0x40, {1, 0});
	putVector(out, kTypes + 0x2EC, kLists + 0x48, {0x2EC0});  // its kind
	for (const std::size_t at : {0x2D8u, 0x2ECu, 0x300u, 0x32Cu}) {
		putVector(out, kTypes + 0x4D4 + at, kLists + 0x50, {});
	}
	return out;
}

constexpr std::size_t kWeapon = 0x200, kAttachment = 0x800, kPoint = 0x600, kOther = 0xC00;

// One weapon with two points, two attachments, and something else.
Bytes makeWeapons() {
	Bytes out(0xE00);
	const auto list = [&](std::size_t at, std::size_t words, std::initializer_list<std::uint32_t> values) {
		put(out, at, static_cast<std::uint32_t>(words));
		put(out, at + 4, static_cast<std::uint32_t>(words + 4 * values.size()));
		for (const std::uint32_t value : values) {
			put(out, words, value);
			words += 4;
		}
	};
	list(0x64, 0x100, {kWeapon});
	list(0x94, 0x110, {kAttachment, kAttachment + 0x200});
	list(0x84, 0x130, {kOther});
	put(out, kOther + 0x190, 0xC7);
	put(out, kOther + 0x194, kOther);
	put(out, kOther + 0x198, 0xF7);
	put(out, kOther + 0x19C, 0xD7);
	put(out, kWeapon + 0x190, 0xAA);
	put(out, kWeapon + 0x194, kWeapon);
	put(out, kWeapon + 0x198, 0xEE);
	put(out, kWeapon + 0x1A0, 0xBB);
	list(kWeapon + 0x1E0, 0x120, {kPoint, kPoint + 0x20});
	for (std::uint32_t i = 0; i < 2; ++i) {
		put(out, kPoint + 0x20 * i, kPoint + 0x20 * i);
		put(out, kPoint + 0x20 * i + 4, 1 - i);
		putFloats(out, kPoint + 0x20 * i + 8, {static_cast<float>(i), 5, 6, 0, 0, 0});
		put(out, kAttachment + 0x200 * i + 0x190, 0xC0 + i);
		put(out, kAttachment + 0x200 * i + 0x194, static_cast<std::uint32_t>(kAttachment + 0x200 * i));
		put(out, kAttachment + 0x200 * i + 0x198, 0xF0 + i);
		put(out, kAttachment + 0x200 * i + 0x19C, 0xD0 + i);
	}
	return out;
}

template <typename Parse>
void hostile(const Bytes &good, const Parse &parse, const std::string &what, std::size_t needed) {
	for (std::size_t size = 0; size < good.size(); ++size) {
		const bool read = parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)));
		check(!read || size >= needed, what + " cut off at " + std::to_string(size));
	}
	std::mt19937 random(7);
	for (int i = 0; i < 20000; ++i) {
		Bytes bad = good;
		for (unsigned k = random() % 4 + 1; k > 0; --k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
		}
		(void)parse(bad);
	}
}

void testCharacters() {
	const Bytes good = makeCharacters();
	const auto read = formats::parseCharacters(good);
	check(read.has_value(), read ? "" : read.error().message);
	if (!read) {
		return;
	}
	check(read->types.size() == 2 && read->types[0].name == 0xA0 && read->types[0].model == 0xB0 && read->types[1].model == 0xB1, "types");
	check(read->types[0].textures == std::vector<std::pair<std::uint32_t, std::uint32_t>>{{1, 2}, {3, 4}} && read->types[1].textures.empty(), "textures");
	check(read->types[0].items == std::vector<std::uint32_t>{0x55, 0x66, 0x77} && read->types[0].gear == std::vector<std::size_t>{1, 0}, "items and gear");
	check(read->types[0].whole == std::array<float, 6>{7, 8, 9, 140, 10, 11} && close(read->types[1].whole[5], 12) && read->types[1].armour == std::array<float, 6>{1, 2, 3, 14, 4, 5}, "health");
	check(read->types[0].concealment == 0.5f && read->types[1].concealment == 1.0f, "concealment");
	check(read->types[0].kind == 0x2EC0 && read->types[1].kind == 0, "kind, one name at 2EC or none");
	check(read->gear.size() == 2 && read->gear[1].name == 0xC1 && read->gear[1].model == 0xD1 && read->gear[1].mount == 0xE1, "gear");
	check(read->mounts.size() == 2 && read->mounts[1].name == 0xE1 && read->mounts[1].bone == 0xF1 && close(read->mounts[1].place[14], 4), "mounts");
	hostile(good, [](const Bytes &bytes) { return formats::parseCharacters(bytes).has_value(); }, "characters", kLists + 0x50);

	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseCharacters(bad), what);
	};
	refused(0x34, 0x28, "a vector that is not where it says");
	refused(kGear + 0x20, 0, "gear that is not where it says");
	refused(0x64, 0x10000000, "far too many mounts");
	refused(0x60, 0xFFFFFFF0, "mounts outside");
	refused(kLists + 0x40, 2, "gear that is not there");
	refused(kTypes + 0x2DC, static_cast<std::uint32_t>(kLists + 12), "half a pair of textures");
	refused(kMounts + 0x10, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN()), "a place that is no number");
	refused(kMounts + 0x1C, std::bit_cast<std::uint32_t>(1e20f), "an angle far from sensible");
	for (const float bad : {std::numeric_limits<float>::quiet_NaN(), -1.0f, 1e9f}) {
		refused(kTypes + 0x40C, std::bit_cast<std::uint32_t>(bad), "health that cannot be");
		refused(kTypes + 0x438, std::bit_cast<std::uint32_t>(bad), "armour that cannot be");
		refused(kTypes + 0x3B8, std::bit_cast<std::uint32_t>(bad * 2), "concealment that cannot be");
	}
	refused(0x80, 0x1400, "a character at the end");
	// Room for its vectors, but not for all of it.
	Bytes late = good;
	const std::size_t start = late.size();
	late.resize(start + 0x400);
	for (const std::size_t at : {0x2D8u, 0x2ECu, 0x300u, 0x32Cu}) {
		putVector(late, start + at, kLists + 0x50, {});
	}
	put(late, 0x84, static_cast<std::uint32_t>(start));
	check(!formats::parseCharacters(late), "a character cut off after its lists");
	// All characters with one long list.
	Bytes shared = good;
	put(shared, kTypes + 0x300, 0);
	put(shared, kTypes + 0x304, static_cast<std::uint32_t>(shared.size() & ~std::size_t{3}));
	check(!formats::parseCharacters(shared), "lists longer than the entry");
}

void testPlace() {
	// As one of the game's was seen: a mount's angles, and the matrix of what is on it.
	const Matrix m = formats::placeOf({1.4f, 0, -1.15f}, {-0.1729f, -3.1416f, 3.4399f});
	const Matrix seen{0.9559f, 0.2935f, 0, 0, 0.2892f, -0.9417f, 0.1719f, 0, 0.0505f, -0.1644f, -0.9851f, 0, 1.4f, 0, -1.15f, 1};
	for (std::size_t i = 0; i < 16; ++i) {
		check(std::abs(m[i] - seen[i]) < 2e-3f, "a place");
	}
	check(formats::placeOf({}, {}) == formats::node::kIdentity, "no place");
}

void testWeapons() {
	const Bytes good = makeWeapons();
	const auto read = formats::parseWeapons(good);
	check(read && read->weapons.size() == 1 && read->weapons[0].name == 0xAA && read->weapons[0].model == 0xBB && read->weapons[0].text == 0xEE && read->attachments[1].text == 0xF1, "weapons");
	check(read && read->attachments.size() == 2 && read->attachments[1].name == 0xC1 && read->attachments[1].model == 0xD1, "attachments");
	check(read && read->others.size() == 1 && read->others[0].name == 0xC7 && read->others[0].model == 0xD7 && read->others[0].text == 0xF7, "and others");
	check(read && read->weapons[0].points.size() == 2 && read->weapons[0].points[0].attachment == 1 && read->weapons[0].points[1].attachment == 0 && close(read->weapons[0].points[1].place[12], 1), "points");
	hostile(good, [](const Bytes &bytes) { return formats::parseWeapons(bytes).has_value(); }, "weapons", kOther + 0x1A0);
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseWeapons(bad), what);
	};
	refused(kWeapon + 0x194, 0, "a weapon that is not where it says");
	refused(kAttachment + 0x194, 0, "an attachment that is not where it says");
	refused(kPoint, 0, "a point that is not where it says");
	refused(kPoint + 4, 2, "a point for an attachment that is not there");
	refused(kPoint + 8, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::infinity()), "a point that is no number");
	refused(kWeapon + 0x1E4, 0x119, "points outside");
	refused(kOther + 0x194, 0, "another that is not where it says");
	refused(0x88, 0xFFFFFFF0, "others outside");
	// Many weapons with the same points.
	Bytes shared = good;
	const std::size_t start = shared.size();
	for (std::size_t i = 0; i < 1000; ++i) {
		put(shared, start + 4 * i, kWeapon);
	}
	put(shared, 0x64, static_cast<std::uint32_t>(start));
	put(shared, 0x68, static_cast<std::uint32_t>(start + 4000));
	check(!formats::parseWeapons(shared), "weapons that share their points");
}

// An entry whose only part has an object 0x77 with two children, one of them hidden, and a grandchild.
struct Tree {
	Bytes bytes = Bytes(0x1000);
	std::vector<formats::Part> parts{{0, 0, {}, {}, {{0x100, 0x100}}, {}}};

	void node(std::size_t at, std::uint32_t hash, bool shown, float x, std::initializer_list<std::uint32_t> meshes, std::initializer_list<std::uint32_t> children) {
		put(bytes, at + 4, hash);
		Matrix m = formats::node::kIdentity;
		m[12] = x;
		for (std::size_t i = 0; i < 16; ++i) {
			putFloats(bytes, at + 0x10 + 4 * i, {m[i]});
		}
		put(bytes, at + 0x98, shown ? 1 : 0);
		const auto list = [&](std::size_t where, std::size_t words, std::initializer_list<std::uint32_t> values) {
			put(bytes, at + where, static_cast<std::uint32_t>(words));
			put(bytes, at + where + 4, static_cast<std::uint32_t>(words + 4 * values.size()));
			for (const std::uint32_t value : values) {
				put(bytes, words, value);
				words += 4;
			}
		};
		list(0x50, at + 0xE0, children);
		list(0x9C, at + 0xF0, meshes);
	}
};

void testModel() {
	Tree tree;
	tree.node(0x100, 0x77, false, 9, {0x10}, {0x200, 0x300});
	tree.node(0x200, 1, true, 2, {0x20}, {0x400});
	tree.node(0x300, 2, false, 3, {0x30}, {0x500});
	tree.node(0x400, 3, true, 4, {0x40}, {});
	tree.node(0x500, 4, true, 5, {0x50}, {});
	const auto found = formats::findModel(tree.bytes, tree.parts, 0x77);
	check(found && *found && (*found)->size() == 3, "the meshes of a model");
	if (found && *found && (*found)->size() == 3) {
		const auto at = [&](std::size_t mesh) {
			for (const formats::ModelMesh &m : **found) {
				if (m.mesh == mesh) {
					return m.place[12];
				}
			}
			return -1.0f;
		};
		// The object itself is where it is put, and shown.
		check(at(0x10) == 0 && at(0x20) == 2 && at(0x40) == 6 && at(0x30) == -1 && at(0x50) == -1, "and where they are");
	}
	const auto none = formats::findModel(tree.bytes, tree.parts, 0x78);
	check(none && !*none, "no such model");
	Tree circle = tree;
	circle.node(0x400, 3, true, 4, {0x40}, {0x200});
	check(!formats::findModel(circle.bytes, circle.parts, 0x77), "a circle of nodes");
	Tree empty = tree;
	empty.node(0x200, 1, true, 2, {}, {0x400});
	empty.node(0x400, 3, true, 4, {}, {0x200});
	check(!formats::findModel(empty.bytes, empty.parts, 0x77), "a circle of nodes without meshes");
	Tree outside = tree;
	outside.node(0x400, 3, true, 4, {0x40}, {0xFF0});
	check(!formats::findModel(outside.bytes, outside.parts, 0x77), "a node outside");
	Tree far = tree;
	far.node(0x400, 3, true, std::numeric_limits<float>::infinity(), {0x40}, {});
	check(!formats::findModel(far.bytes, far.parts, 0x77), "a node that is nowhere");
	Tree skewed = tree;
	putFloats(skewed.bytes, 0x40 * 0x10 + 0x10 + 12, {1});
	check(!formats::findModel(skewed.bytes, skewed.parts, 0x77), "a node that is not only placed");
	std::mt19937 random(3);
	for (int i = 0; i < 5000; ++i) {
		Bytes bad = tree.bytes;
		for (int k = 0; k < 3; ++k) {
			bad[0x100 + random() % 0x500] = static_cast<std::byte>(random());
		}
		(void)formats::findModel(bad, tree.parts, 0x77);
	}
}

constexpr std::uint32_t kName = 0x98197A65;

// A script that puts its second object at 1 2 3 with a turn of -0.5, and its first somewhere else. With a word more in the header or not.
Bytes makeScript(std::size_t shift = 0) {
	Bytes out(0x400);
	put(out, 4, shift != 0 ? 0x18 : 0x14);
	put(out, 0x20 + shift, 0x60);
	put(out, 0x60, 0x68);
	put(out, 0x64, 3);
	put(out, 0x68, 0x1111);
	put(out, 0x6C, kName);
	put(out, 0x70, 0x2222);
	put(out, 0x40 + shift, 0x80);
	put(out, 0x44 + shift, 0x84);
	put(out, 0x80, 0x100);
	put(out, 0x128, 0x190);  // symbols of its own: 2, 0, 1
	put(out, 0x12C, 3);
	put(out, 0x190, 2, 2);
	put(out, 0x192, 0, 2);
	put(out, 0x194, 1, 2);
	put(out, 0x13A, 2, 1);
	put(out, 0x144, 0x1A0);
	put(out, 0x1A0, 0x100000);  // the first
	put(out, 0x1A8, 0x100200);  // the third
	put(out, 0x160, 0x200);
	const std::uint32_t command = 0x14, block = 0x1C;
	put(out, 0x164, 2 * block + 4 + 4 * command);
	put(out, 0x20C, block + 4 + 2 * command);
	std::size_t at = 0x21C;
	put(out, at, 0x00100063);  // a command of one word
	at += 4;
	const auto place = [&](std::uint32_t number, std::uint32_t object, std::initializer_list<float> values) {
		put(out, at, 0x00500000 | number);
		put(out, at + 4, object << 16 | 1);
		putFloats(out, at + 8, values);
		at += command;
	};
	place(0x15, 0, {7, 8, 9});
	place(0x15, 1, {1, 2, 3});
	put(out, at + 0xC, block + 2 * command);
	at += block;
	place(0x16, 1, {0, -0.5f, 0});
	place(0x16, 0, {0, 4, 0});
	return out;
}

void testScript() {
	for (const std::size_t shift : {0u, 4u}) {
		const auto found = formats::findPlacing(makeScript(shift), kName);
		check(found && *found, found ? "a placing" : found.error().message);
		if (found && *found) {
			check((*found)->position == std::array<float, 3>{1, 2, 3} && close((*found)->heading, -0.5f + 3.14159265f), "where, and which way");
		}
	}
	const auto other = formats::findPlacing(makeScript(), 0x2222);
	check(other && *other && (*other)->position[0] == 7 && close((*other)->heading, 4 - 3.14159265f), "another, with a heading of no more than half a turn");
	const auto none = formats::findPlacing(makeScript(), 0x3333);
	check(none && !*none, "nobody");
	// Its script is named by its own first symbol, which is the entry's third; the turn is in its second block.
	const auto run = formats::findPlacing(makeScript(), kName, [](std::uint32_t script, std::size_t) { return script == 0x2222; });
	const auto notRun = formats::findPlacing(makeScript(), kName, [](std::uint32_t script, std::size_t) { return script != 0x2222; });
	const auto firstOnly = formats::findPlacing(makeScript(), kName, [](std::uint32_t, std::size_t block) { return block == 0; });
	check(run && *run && notRun && !*notRun && firstOnly && !*firstOnly, "only of a script and blocks that run");
	Bytes half = makeScript();
	put(half, 0x26C + 0x1C, 0x00500017);
	check(formats::findPlacing(half, kName).has_value(), "another command");
	hostile(makeScript(), [](const Bytes &bytes) { return formats::findPlacing(bytes, kName).has_value(); }, "script", 0x200 + 2 * 0x1C + 4 + 4 * 0x14);
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what, std::size_t size = 4) {
		Bytes bad = makeScript();
		put(bad, at, value, size);
		check(!formats::findPlacing(bad, kName), what);
	};
	refused(0x20C, 0x1B, "a block shorter than its header");
	refused(0x20C, 0x400, "a block longer than the code");
	refused(0x21E, 0, "a command of no words", 2);
	refused(0x21E, 0xFFF0, "a command longer than its block", 2);
	refused(0x164, 0x1000, "code outside");
	refused(0x144, 0x3FC, "objects outside");
	refused(0x12C, 0x7FFFFFFF, "symbols outside");
	refused(0x64, 0x7FFFFFFF, "symbols of the entry outside");
	// The second object's symbol is after the last of its script's.
	Bytes past = makeScript();
	put(past, 0x196, 1, 2);
	put(past, 0x1A8, 0x100300);
	const auto stranger = formats::findPlacing(past, kName);
	check(stranger && !*stranger, "a symbol that is not the script's");
	// A command of four words has no z; what follows it is another one.
	Bytes shorter = makeScript();
	const std::size_t moved = 0x21C + 4 + 0x14;
	put(shorter, moved, 0x00400015);
	put(shorter, moved + 0x10, 0x00100063);
	const auto flat = formats::findPlacing(shorter, kName);
	check(flat && !*flat, "a place of two numbers");
	// A place that is no number is none.
	Bytes bad = makeScript();
	putFloats(bad, 0x23C, {std::numeric_limits<float>::quiet_NaN()});
	const auto nowhere = formats::findPlacing(bad, kName);
	check(nowhere && !*nowhere, "a place that is no number");
	// Many scripts with the same code.
	Bytes many = makeScript();
	put(many, 0x44, 0x80 + 4 * 0x100);
	many.resize(0x1000);
	for (std::size_t i = 0; i < 0x100; ++i) {
		put(many, 0x800 + 4 * i, 0x100);
	}
	put(many, 0x40, 0x800);
	put(many, 0x44, 0x800 + 4 * 0x100);
	put(many, 0x6C, 0x9999);
	check(!formats::findPlacing(many, kName), "scripts that share their code");
}

}  // namespace

int main() {
	testCharacters();
	testPlace();
	testWeapons();
	testModel();
	testScript();
	return failures == 0 ? 0 : 1;
}
