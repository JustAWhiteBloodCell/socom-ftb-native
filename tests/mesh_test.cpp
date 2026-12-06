#include <algorithm>
#include <bit>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

#include "formats/mesh.h"
#include "formats/mesh_140.h"
#include "formats/mesh_180.h"
#include "formats/parts.h"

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

std::size_t up(std::size_t n) { return (n + 63) / 64 * 64; }

// Float positions only: stride 12. With 16-bit texture, 8888 color, 8-bit normal: stride 24, position at 12.
constexpr std::uint32_t kPlain = 0x180, kFull = 0x1BE;

struct Lists {
	std::vector<std::vector<std::uint32_t>> lists;
	std::uint32_t low = 1;
	std::uint32_t high = 0;
	std::size_t dataBytes = 0;
};

std::size_t listsStart(const Lists &l) { return 0x80 + 0x140 * (l.low + l.high); }

// Fills the gaps with 0x12 bytes: a parser that scans for a list instead of aligning would trip on them.
Bytes makeMesh(const Lists &l) {
	std::size_t end = listsStart(l);
	for (const auto &list : l.lists) {
		end = up(end) + 4 * list.size();
	}
	const std::size_t data = up(end);
	Bytes out(data + l.dataBytes, std::byte{0x12});
	std::fill_n(out.begin(), listsStart(l), std::byte{0});
	for (std::size_t corner = 0; corner < 8; ++corner) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			putFloat(out, 0x0C + 12 * corner + 4 * axis, (corner >> axis & 1) != 0 ? 2.0f : -1.0f);
		}
	}
	put(out, 0x6C, 0x80);
	put(out, 0x70, l.low | l.high << 16);
	put(out, 0x74, l.high == 0 ? 0 : 0x80 + 0x140 * l.low);
	put(out, 0x78, 0xFFFFFFFF);
	for (std::size_t i = 0; i < l.low + l.high; ++i) {
		put(out, 0x80 + 0x140 * i, 0x20000000);
	}
	std::size_t at = listsStart(l);
	for (const auto &list : l.lists) {
		at = up(at);
		for (const std::uint32_t word : list) {
			put(out, at, word);
			at += 4;
		}
	}
	for (std::size_t i = 0; i + 4 <= l.dataBytes; i += 4) {
		putFloat(out, data + i, static_cast<float>(i));
	}
	return out;
}

std::vector<std::uint32_t> list(std::uint32_t format, std::vector<std::uint32_t> rest) {
	rest.insert(rest.begin(), {0x12000000 | format, 0x10000000});
	rest.push_back(0x0B000000);
	return rest;
}

const std::uint32_t kAddress0 = 0x01000000;

// 3 vertices, then 4 more in a second group, with the other format, right after them.
Lists twoLists() {
	return {{list(kPlain, {kAddress0, 0x04040002, 0x04030001, 0}), list(kFull, {0x04040004})}, 1, 1, 36 + 96};
}

void testMesh() {
	const Bytes bytes = makeMesh(twoLists());
	const auto mesh = parseMesh(bytes);
	check(mesh.has_value(), mesh ? "" : "mesh: " + mesh.error().message);
	if (!mesh) {
		return;
	}
	check(mesh->lists.size() == 2 && mesh->firstGroup == 1, "lists and groups");
	check(mesh->box[0] == std::array{-1.0f, -1.0f, -1.0f} && mesh->box[6] == std::array{-1.0f, 2.0f, 2.0f}, "box");
	const auto &a = mesh->lists[0];
	const auto &b = mesh->lists[1];
	check(a.count == 3 && a.draws.size() == 2 && a.draws[0].primitive == 4 && a.draws[1].primitive == 3 && a.draws[0].count == 2, "draws");
	check(a.format.stride == 12 && a.format.position == 0 && a.format.weights == 0, "plain format");
	check(b.format.stride == 24 && b.format.position == 12, "full format");
	check(a.vertices == up(listsStart(twoLists()) + 64 + 12) && b.vertices == a.vertices + 36, "lists are packed");
	check(position(bytes, a, 2) == std::array{24.0f, 28.0f, 32.0f}, "position");
	check(position(bytes, b, 1) == std::array{36.0f + 36, 36.0f + 40, 36.0f + 44}, "position in the second list");

	// FTB2's reader is the parser: the same lists, and the same refusals, by its layout's name.
	const Mesh140 reader;
	const MeshReader &asked = reader;
	const auto read = asked.read(bytes);
	check(asked.layout() == "mesh-140" && read && read->lists.size() == mesh->lists.size() && read->firstGroup == mesh->firstGroup &&
			  read->lists[1].vertices == b.vertices && read->materials.size() == mesh->materials.size(),
		  "Mesh140 reads as parseMesh");
	const auto cut = asked.read(std::span(bytes).first(bytes.size() / 2));
	const auto cutParsed = parseMesh(std::span(bytes).first(bytes.size() / 2));
	check(!cut && !cutParsed && cut.error().message == cutParsed.error().message, "Mesh140 refuses as parseMesh");

	const auto both = parseMesh(makeMesh({{list(kPlain, {kAddress0, 0x04000002}), list(kPlain, {kAddress0, 0x04000001})}, 2, 0, 36}));
	check(both && both->lists[1].vertices == both->lists[0].vertices + 24, "a zero address does not restart");
	// 8 weights of 8 bits, then 8-bit texture, 16-bit color, 16-bit normal: 8 + 2 + 2 + 6 = 18, position at 20.
	const std::uint32_t weighted = 1u << 9 | 7u << 14 | 1u | 4u << 2 | 2u << 5 | 3u << 7;
	const auto skinned = parseMesh(makeMesh({{list(weighted, {kAddress0, 0x04000002})}, 1, 0, 72}));
	check(skinned && skinned->lists[0].format.weights == 8 && skinned->lists[0].format.position == 20 &&
			  skinned->lists[0].format.stride == 32 && skinned->lists[0].format.uv == 8 && skinned->lists[0].format.color == 10,
		  "weighted format");
	// Bones of both lists first, 8 and 3 bytes padded to 12, then the vertices of both.
	const std::uint32_t three = 1u << 9 | 2u << 14 | 3u << 7;
	Bytes boned = makeMesh({{list(weighted, {kAddress0, 0x04000001}), list(three, {kAddress0, 0x04000001})}, 2, 0, 12 + 32 + 16});
	const auto places = parseMesh(boned);
	check(places.has_value(), "bones");
	if (places) {
		const std::size_t start = boned.size() - (12 + 32 + 16);
		for (std::size_t i = 0; i < 12; ++i) {
			boned[start + i] = static_cast<std::byte>(40 + i);
		}
		const auto again = parseMesh(boned);
		check(again && again->lists[0].vertices == start + 12 && again->lists[1].vertices == start + 44, "vertices follow the bones");
		check(again && again->lists[0].bones == std::vector<std::uint8_t>{40, 41, 42, 43, 44, 45, 46, 47} &&
				  again->lists[1].bones == std::vector<std::uint8_t>{48, 49, 50}, "bone lists");
	}
	check(!parseMesh(makeMesh({{list(weighted, {kAddress0})}, 1, 0, 7})) && parseMesh(makeMesh({{list(weighted, {kAddress0})}, 1, 0, 8})),
		  "bones that just fit");
	// 8-bit texture and normal, 5 bytes: the position is aligned up to 8.
	const auto narrow = parseMesh(makeMesh({{list(1u | 1u << 5 | 3u << 7, {kAddress0, 0x04000001})}, 1, 0, 64}));
	check(narrow && narrow->lists[0].format.position == 8 && narrow->lists[0].format.stride == 20, "alignment");
}

void reject(const std::string &what, ErrorCode code, const std::string &reason, const Lists &lists,
			const std::function<void(Bytes &)> &damage = [](Bytes &) {}) {
	Bytes bytes = makeMesh(lists);
	damage(bytes);
	const auto mesh = parseMesh(bytes);
	check(!mesh && mesh.error().code == code && mesh.error().message.contains(reason),
		  what + (mesh ? " (parsed)" : ": " + mesh.error().message));
}

void testVertices() {
	// Full: 16-bit texture at 0, 8888 color at 4, normal at 8, position at 12.
	const Lists full{{list(kFull, {kAddress0, 0x04000002})}, 1, 0, 48};
	Bytes bytes = makeMesh(full);
	const std::size_t at = bytes.size() - 24;
	put(bytes, at, 0xC0002000);  // u 0x2000, v 0xC000: not signed
	put(bytes, at + 4, 0x04030201);
	const auto mesh = parseMesh(bytes);
	check(mesh.has_value(), "vertices");
	if (mesh) {
		const MeshVertex v = vertex(bytes, mesh->lists[0], 1);
		check(v.uv == std::array{0.25f, 1.5f} && v.color == std::array<std::uint8_t, 4>{1, 2, 3, 4} && v.position == position(bytes, mesh->lists[0], 1),
			  "full vertex");
	}
	struct Case {
		std::uint32_t format;
		std::uint32_t uv, color;  // where they are put
		std::uint32_t uvWord, colorWord;
		std::array<float, 2> u;
		std::optional<std::array<std::uint8_t, 4>> rgba;
	};
	const Case cases[] = {
		{kPlain | 1, 0, 2, 0xC040, 0xC040, {0.5f, 1.5f}, {}},
		{kPlain | 3, 0, 0, 0x3F000000, 0x3F000000, {0.5f, 0}, {}},
		{kPlain | 2 | 6 << 2, 0, 4, 0, 0x1234, {0, 0}, std::array<std::uint8_t, 4>{68, 51, 34, 17}},
		{kPlain | 2 | 5 << 2, 0, 4, 0, 0x801F, {0, 0}, std::array<std::uint8_t, 4>{255, 0, 0, 255}},
		{kPlain | 2 | 4 << 2, 0, 4, 0, 0x07E0, {0, 0}, std::array<std::uint8_t, 4>{0, 255, 0, 255}},
		{kPlain, 0, 0, 0, 0, {0, 0}, {}},
	};
	for (const Case &c : cases) {
		Bytes one = makeMesh({{list(c.format, {kAddress0, 0x04000001})}, 1, 0, 32});
		const auto parsed = parseMesh(one);
		check(parsed.has_value(), "vertex format");
		if (!parsed) {
			continue;
		}
		const std::size_t start = parsed->lists[0].vertices;
		std::fill_n(one.begin() + static_cast<std::ptrdiff_t>(start), 12, std::byte{0});
		put(one, start + c.uv, c.uvWord);
		if (c.color != c.uv) {
			put(one, start + c.color, c.rgba ? c.colorWord : 0);
		}
		const MeshVertex v = vertex(one, parsed->lists[0], 0);
		check(v.uv == c.u && v.color == c.rgba, "vertex of format " + std::to_string(c.format));
	}
}

void testMaterials() {
	Bytes bytes = makeMesh(twoLists());
	const std::size_t second = 0x80 + 0x140;
	put(bytes, second + 0x04, 0x1F000001);
	put(bytes, second + 0x0C, 0x1D000001);
	put(bytes, second + 0x14, 0xE7000001);
	put(bytes, second + 0x6C, 0x580000FF);
	for (std::size_t i = 0; i < 24; ++i) {
		putFloat(bytes, second + 0x80 + 4 * i, static_cast<float>(i % 3 + (i < 12 ? 10 : 0)));
	}
	put(bytes, second + 0x74, 0xCAFEF00D);
	put(bytes, second + 0xFC, 0x80112233);
	for (std::size_t i = 0; i < 4; ++i) {
		putFloat(bytes, second + 0x100 + 4 * i, static_cast<float>(i) + 0.5f);
	}
	const auto mesh = parseMesh(bytes);
	check(mesh && mesh->materials.size() == 2, "materials");
	if (mesh && mesh->materials.size() == 2) {
		const Material &a = mesh->materials[0], &b = mesh->materials[1];
		check(a.texture == 0 && !a.fogged && !a.culled && a.writesDepth, "first material");
		// The first block is zero, so that its alpha is below 255.
		check(a.translucent && !a.secondGroup && !b.translucent && b.secondGroup && b.middle == std::array{5.0f, 6.0f, 7.0f}, "translucent and middle");
		Bytes flagged = bytes;
		put(flagged, second + 0x118, 0x01000000);
		check(parseMesh(flagged)->materials[1].translucent, "translucent by its flag");
		check(b.texture == 0xCAFEF00D && b.fogged && b.culled && !b.writesDepth && b.uvScale == std::array{0.5f, 1.5f} &&
				  b.uvOffset == std::array{2.5f, 3.5f} && b.color == std::array<std::uint8_t, 4>{0x11, 0x22, 0x33, 0x80}, "second material");
	}
}

void testMeshRejects() {
	const auto corrupt = ErrorCode::Corrupt, unsupported = ErrorCode::Unsupported;
	const Lists good = twoLists();
	reject("short", corrupt, "shorter", good, [](Bytes &b) { b.resize(0x7F); });
	reject("word 6C", unsupported, "layout", good, [](Bytes &b) { put(b, 0x6C, 0x84); });
	reject("word 78", unsupported, "layout", good, [](Bytes &b) { put(b, 0x78, 1); });
	reject("no blocks", corrupt, "count", good, [](Bytes &b) { put(b, 0x70, 0); });
	reject("too many blocks", corrupt, "count", good, [](Bytes &b) { put(b, 0x70, 0xFFFF); });
	reject("too many in the second group", corrupt, "count", good, [](Bytes &b) { put(b, 0x70, 0xFFFF0001); });
	reject("second group unset", corrupt, "second group", good, [](Bytes &b) { put(b, 0x74, 0); });
	reject("second group elsewhere", corrupt, "second group", good, [](Bytes &b) { put(b, 0x74, 0x200); });
	reject("second group without blocks", corrupt, "second group", {{list(kPlain, {kAddress0, 0x04000001})}, 1, 0, 12},
		   [](Bytes &b) { put(b, 0x74, 0x1C0); });
	reject("block", corrupt, "state block", good, [](Bytes &b) { put(b, 0x1C0, 0x21000000); });
	reject("no format", corrupt, "start with", {{{kAddress0, 0x0B000000}}, 1, 0, 0});
	reject("no return", corrupt, "does not end", {{list(kPlain, {kAddress0, 0x04000001})}, 1, 0, 0},
		   [](Bytes &b) { b.resize(0x1C0 + 16); });
	reject("two formats", unsupported, "two vertex formats", {{list(kPlain, {0x12000180})}, 1, 0, 0});
	reject("base", unsupported, "stored vertex address", {{list(kPlain, {0x10000001})}, 1, 0, 0});
	reject("address", unsupported, "stored vertex address", {{list(kPlain, {0x01000010, 0x04000001})}, 1, 0, 64});
	reject("second list one vertex too many", corrupt, "outside",
		   {{list(kPlain, {kAddress0, 0x04000002}), list(kPlain, {kAddress0, 0x04000002})}, 2, 0, 47});
	reject("primitive 7", unsupported, "primitive", {{list(kPlain, {kAddress0, 0x04070001})}, 1, 0, 64});
	reject("index address", unsupported, "draw command 2", {{list(kPlain, {0x02000000})}, 1, 0, 0});
	for (const std::uint32_t bit : {11u, 12u, 17u, 18u, 23u}) {
		reject("format bit", unsupported, "indexed", {{list(kPlain | 1u << bit, {})}, 1, 0, 0});
	}
	for (const std::uint32_t form : {0u, 1u, 2u}) {
		reject("position format", unsupported, "not floats", {{list(form << 7, {})}, 1, 0, 0});
	}
	for (const std::uint32_t color : {1u, 2u, 3u}) {
		reject("color", unsupported, "color", {{list(kPlain | color << 2, {})}, 1, 0, 0});
	}
	reject("one vertex too many", corrupt, "outside", {{list(kPlain, {kAddress0, 0x04000003})}, 1, 0, 35});
	check(parseMesh(makeMesh({{list(kPlain, {kAddress0, 0x04000003})}, 1, 0, 36})).has_value(), "vertices that just fit");
}

// Two parts. Part 0 at 16 has one texture and two objects in each other table, part 1 has none.
Bytes makeParts() {
	Bytes out(0x200);
	put(out, 0, 2);
	put(out, 4, 0x200);
	put(out, 8, 0x10);
	put(out, 12, 0x180);
	put(out, 0x10, 0xABCD);
	put(out, 0x14, 6);
	const auto tables = [&](std::size_t part, std::array<std::uint32_t, 3> second, std::array<std::uint32_t, 3> first,
							std::array<std::uint32_t, 3> third) {
		for (std::size_t i = 0; i < 3; ++i) {
			put(out, part + 0x18 + 4 * i, second[i]);
			put(out, part + 0x28 + 4 * i, first[i]);
			put(out, part + 0x38 + 4 * i, third[i]);
		}
	};
	tables(0x10, {0x100, 0x108, 0x110}, {0x80, 0x88, 0x88}, {0x54, 0x58, 0x58});
	put(out, 0x54, 0x60);
	put(out, 0x80, 0x90);
	put(out, 0x84, 0xC0);
	put(out, 0x100, 0x120);
	put(out, 0x104, 0x160);
	tables(0x180, {0x1F0, 0x1F0, 0x1F0}, {0x1D0, 0x1D0, 0x1D0}, {0x1C4, 0x1C4, 0x1C4});
	return out;
}

void rejectParts(const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
	Bytes bytes = makeParts();
	damage(bytes);
	const auto parts = parseParts(bytes);
	check(!parts && parts.error().code == ErrorCode::Corrupt && parts.error().message.contains(reason),
		  "parts " + what + (parts ? " (parsed)" : ": " + parts.error().message));
}

void testScrolls() {
	// The room between the last object of the first table and the second table: from 34 on, two records and 64 bytes.
	const auto make = [] {
		Bytes out = makeParts();
		Bytes grown(0x300);
		std::copy(out.begin(), out.begin() + 0x100, grown.begin());
		std::copy(out.begin() + 0x100, out.end(), grown.begin() + 0x180);
		// The second table and its two objects move up by 80, and so do the last part and the end.
		put(grown, 4, 0x300);
		put(grown, 12, 0x200);
		for (std::size_t i = 0; i < 3; ++i) {
			put(grown, 0x28 + 4 * i, static_cast<std::uint32_t>(0x180 + 8 * std::min<std::size_t>(i, 2)));
		}
		put(grown, 0x2C, 0x188);
		put(grown, 0x30, 0x190);
		put(grown, 0x180, 0x1A0);
		put(grown, 0x184, 0x1E0);
		for (std::size_t i = 0; i < 9; ++i) {
			put(grown, 0x200 + 0x18 + 4 * i + (i / 3) * 4, 0x270 - 0x20 * static_cast<std::uint32_t>(i / 3));
		}
		put(grown, 0x10 + 0x34, 0x180 - 64 - 48 - 0x10);
		const std::size_t at = 0x180 - 64 - 48;
		for (std::size_t i = 0; i < 2; ++i) {
			put(grown, at + 24 * i, i == 0 ? 0xAAAA : 0xBBBB);
			put(grown, at + 24 * i + 4, 0x12340000 | static_cast<std::uint32_t>(i));
			putFloat(grown, at + 24 * i + 8, 0.5f);
			putFloat(grown, at + 24 * i + 12, i == 0 ? -0.25f : 0);
			put(grown, at + 24 * i + 16, 0xFFFFFFFF);
		}
		return grown;
	};
	const auto parse = [](const Bytes &bytes) {
		const auto parts = parseParts(bytes);
		check(parts.has_value(), parts ? "" : "scrolls: " + parts.error().message);
		return parts && !parts->empty() ? (*parts)[0].scrolls : std::vector<Scroll>{};
	};
	const auto good = parse(make());
	check(good.size() == 2 && good[0].mesh == 0xAAAA && good[0].block == 0 && good[0].speed == std::array{0.5f, -0.25f} && good[1].mesh == 0xBBBB &&
			  good[1].block == 1, "scrolls");
	constexpr std::size_t kAt = 0x180 - 64 - 48;
	const auto none = [&](const std::string &what, std::size_t at, std::uint32_t value) {
		Bytes bytes = make();
		put(bytes, at, value);
		check(parse(bytes).empty(), "no scrolls: " + what);
	};
	none("room", 0x44, 0x180 - 64 - 47 - 0x10);
	none("too little room", 0x44, 0x180 - 63 - 0x10);
	none("after the second table", 0x44, 0x190 - 0x10);
	none("far away", 0x44, 0xFFFFFFFF);
	none("word 10", kAt + 16, 0);
	none("word 14", kAt + 24 + 20, 1);
	none("speed", kAt + 8, 0x7F800000);
	none("other speed", kAt + 24 + 12, 0x7FC00000);
	// 8 bytes too many after two good records.
	Bytes loose = make();
	for (std::size_t i = 0; i < 2; ++i) {
		const std::size_t at = kAt - 8 + 24 * i;
		put(loose, at, 0xAAAA);
		put(loose, at + 4, 0);
		putFloat(loose, at + 8, 1);
		putFloat(loose, at + 12, 1);
		put(loose, at + 16, 0xFFFFFFFF);
		put(loose, at + 20, 0);
	}
	put(loose, 0x44, kAt - 8 - 0x10);
	check(parse(loose).empty(), "no scrolls: room for a third of a record");
	Bytes empty = make();
	put(empty, 0x44, 0x180 - 64 - 0x10);
	check(parse(empty).empty(), "an empty table");

	Bytes object = makeMesh(twoLists());
	put(object, 8, 0xAAAA);
	auto mesh = parseMesh(object);
	check(mesh && mesh->hash == 0xAAAA, "mesh hash");
	if (mesh) {
		const std::vector<Scroll> scrolls{{0xBBBB, 0, {9, 9}}, {0xAAAA, 1, {0.5f, 0.25f}}, {0xAAAA, 2, {9, 9}}};
		applyScrolls(*mesh, scrolls);
		check(mesh->materials[0].scroll == std::array{0.0f, 0.0f} && mesh->materials[1].scroll == std::array{0.5f, 0.25f}, "scrolling material");
	}
}

void testParts() {
	const auto parts = parseParts(makeParts());
	check(parts && parts->size() == 2, "parts");
	if (parts && parts->size() == 2) {
		const Part &p = (*parts)[0];
		check(p.hash == 0xABCD && p.kind == 6 && p.meshes.size() == 2 && p.secondary.size() == 2, "part");
		check(p.textures.size() == 1 && p.textures[0].offset == 0x60 && p.textures[0].size == 0x20, "texture range");
		check(p.meshes[0].offset == 0x90 && p.meshes[0].size == 0x30 && p.meshes[1].size == 0x40, "mesh ranges");
		check(p.secondary[0].offset == 0x120 && p.secondary[0].size == 0x40 && p.secondary[1].size == 0x20, "second ranges");
		check((*parts)[1].meshes.empty() && (*parts)[1].secondary.empty(), "empty tables");
	}
	Bytes none(64);
	put(none, 4, 64);
	const auto empty = parseParts(none);
	check(empty && empty->empty(), "no parts");

	rejectParts("short", "shorter", [](Bytes &b) { b.resize(7); });
	rejectParts("size", "entry size", [](Bytes &b) { put(b, 4, 0x1F0); });
	rejectParts("count", "part count", [](Bytes &b) { put(b, 0, 65); });
	rejectParts("count past the end", "part count", [](Bytes &b) {
		b.resize(16);
		put(b, 4, 16);
		put(b, 0, 3);
	});
	rejectParts("first offset", "part offsets", [](Bytes &b) { put(b, 8, 0x14); });
	rejectParts("descending", "part offsets", [](Bytes &b) { put(b, 12, 0x10); });
	rejectParts("outside", "part offsets", [](Bytes &b) { put(b, 12, 0x204); });
	rejectParts("header", "shorter than its header", [](Bytes &b) { put(b, 12, 0x1FC); });
	struct Word {
		std::size_t at;
		std::uint32_t value;
	};
	for (const Word w : {Word{0x48, 0xC}, Word{0x4C, 0x50}, Word{0x50, 0x54}, Word{0x50, 0x84}, Word{0x38, 0x54}, Word{0x3C, 0x7C},
						 Word{0x40, 0x84}, Word{0x28, 0x84}, Word{0x2C, 0xFC}, Word{0x30, 0x104}, Word{0x30, 0x184}}) {
		rejectParts("order", "out of order", [&](Bytes &b) { put(b, w.at, w.value); });
	}
	rejectParts("table size", "table size", [](Bytes &b) { put(b, 0x3C, 0x86); });
	rejectParts("unaligned", "outside its region", [](Bytes &b) { put(b, 0x84, 0xC8); });
	rejectParts("before the region", "outside its region", [](Bytes &b) { put(b, 0x80, 0x80); });
	rejectParts("in the next table", "outside its region", [](Bytes &b) { put(b, 0x84, 0x100); });
	rejectParts("texture in the mesh table", "outside its region", [](Bytes &b) { put(b, 0x54, 0x80); });
	rejectParts("in the next part", "outside its region", [](Bytes &b) { put(b, 0x104, 0x180); });
	rejectParts("too small", "outside its region", [](Bytes &b) {
		// The last object starts at 0xF0 and the region ends 2 bytes later.
		put(b, 0x84, 0xF0);
		put(b, 0x28, 0xF2);
	});
	rejectParts("not ascending", "table order", [](Bytes &b) { put(b, 0x84, 0x90); });
}

void testDamage() {
	std::mt19937 random(3);
	const Bytes mesh = makeMesh(twoLists());
	const Bytes parts = makeParts();
	const auto useMesh = [](const Bytes &bytes) {
		if (const auto parsed = parseMesh(bytes)) {
			for (const DrawList &l : parsed->lists) {
				for (std::size_t i = 0; i < l.count; ++i) {
					(void)vertex(bytes, l, i);
				}
			}
		}
	};
	const auto useParts = [](const Bytes &bytes) {
		if (const auto parsed = parseParts(bytes)) {
			for (const Part &p : *parsed) {
				for (const auto *table : {&p.textures, &p.meshes, &p.secondary}) {
					for (const ObjectRange &r : *table) {
						check(r.size >= 4 && r.offset <= bytes.size() && r.size <= bytes.size() - r.offset, "range inside");
					}
				}
			}
		}
	};
	for (std::size_t size = 0; size < mesh.size(); ++size) {
		useMesh(Bytes(mesh.begin(), mesh.begin() + static_cast<std::ptrdiff_t>(size)));
	}
	for (std::size_t size = 0; size < parts.size(); ++size) {
		Bytes cut(parts.begin(), parts.begin() + static_cast<std::ptrdiff_t>(size));
		if (size >= 8) {
			put(cut, 4, static_cast<std::uint32_t>(size));
		}
		useParts(cut);
	}
	for (int n = 0; n < 40000; ++n) {
		Bytes a = mesh, b = parts;
		for (int k = 0; k < 2; ++k) {
			a[0x6C + random() % (a.size() - 0x6C)] = static_cast<std::byte>(random());
			b[random() % b.size()] = static_cast<std::byte>(random());
		}
		useMesh(a);
		useParts(b);
	}
}

// The layout of 0x180 (docs/re/ftb1.md): blocks with their draw and format, a byte for each weight after them, padded to 16, then the vertices.
struct Block180 {
	std::uint32_t format = kPlain;
	std::uint32_t primitive = 4;
	std::uint32_t count = 3;
	std::vector<std::uint8_t> bones;  // as many as the format's weights
};

std::size_t stride180(std::uint32_t format) {
	const std::size_t weights = (format >> 9 & 3) != 0 ? (format >> 14 & 7) + 1 : 0;
	std::size_t offset = weights;
	if ((format & 3) == 2) {
		offset = (offset + 1) / 2 * 2 + 4;
	}
	if (const std::uint32_t color = format >> 2 & 7; color == 7) {
		offset = (offset + 3) / 4 * 4 + 4;
	} else if (color >= 4) {
		offset = (offset + 1) / 2 * 2 + 2;
	}
	if ((format >> 5 & 3) == 1) {
		offset += 3;
	}
	return (offset + 3) / 4 * 4 + 12;
}

Bytes make180(const std::vector<Block180> &blocks, std::size_t extraVertices = 0) {
	std::size_t bones = 0, vertices = 0;
	for (const Block180 &b : blocks) {
		bones += b.bones.size();
		vertices += stride180(b.format) * b.count;
	}
	const std::size_t start = 0x80 + 0x180 * blocks.size() + (bones + 15) / 16 * 16;
	Bytes out(start + vertices + extraVertices, std::byte{0});
	for (std::size_t corner = 0; corner < 8; ++corner) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			putFloat(out, 0x0C + 12 * corner + 4 * axis, (corner >> axis & 1) != 0 ? 2.0f : -1.0f);
		}
	}
	put(out, 0x08, 0xABCDEF01);
	put(out, 0x70, static_cast<std::uint32_t>(start));
	put(out, 0x74, 0x80);
	put(out, 0x78, static_cast<std::uint32_t>(blocks.size()) | (bones != 0 ? 4u << 16 : 0u));
	std::size_t bone = 0x80 + 0x180 * blocks.size();
	for (std::size_t i = 0; i < blocks.size(); ++i) {
		const Block180 &b = blocks[i];
		const std::size_t at = 0x80 + 0x180 * i;
		put(out, at + 0x00, 0x1F000001);
		put(out, at + 0x08, 0x580000FF);
		put(out, at + 0x18, 0x1D000001);
		put(out, at + 0x20, 0xE7000000);
		put(out, at + 0xB0, 0x1000 + static_cast<std::uint32_t>(i));
		put(out, at + 0x128, static_cast<std::uint32_t>(stride180(b.format)) << 24 | b.primitive << 16 | b.count);
		put(out, at + 0x12C, b.format);
		putFloat(out, at + 0x138, 13);
		putFloat(out, at + 0x13C, 14);
		put(out, at + 0x150, 0xFF7F7F7F);
		for (const std::uint8_t one : b.bones) {
			out[bone++] = static_cast<std::byte>(one);
		}
	}
	for (std::size_t i = start; i + 4 <= start + vertices; i += 4) {
		putFloat(out, i, static_cast<float>(i - start));
	}
	return out;
}

void testMesh180() {
	const Mesh180 reader;
	check(reader.layout() == "mesh-180", "180: its layout's name");
	// A plain block of a strip of 3, and one of 2 triangles' 6 with color: one list each, the vertices one after the other.
	const Bytes bytes = make180({{kPlain, 4, 3, {}}, {kFull, 3, 6, {}}});
	const auto mesh = reader.read(bytes);
	check(mesh.has_value(), "180: parses" + (mesh ? "" : ": " + mesh.error().message));
	if (!mesh) {
		return;
	}
	check(mesh->hash == 0xABCDEF01 && mesh->box[7] == std::array{2.0f, 2.0f, 2.0f} && mesh->box[0] == std::array{-1.0f, -1.0f, -1.0f}, "180: hash and box");
	check(mesh->lists.size() == 2 && mesh->materials.size() == 2 && mesh->firstGroup == 2, "180: a list and a material a block");
	const DrawList &a = mesh->lists[0], &b = mesh->lists[1];
	const std::size_t start = 0x80 + 0x180 * 2;
	check(a.vertices == start && a.count == 3 && a.draws.size() == 1 && a.draws[0].primitive == 4 && a.format.stride == 12, "180: the first list");
	check(b.vertices == start + 36 && b.count == 6 && b.draws[0].primitive == 3 && b.format.stride == 24, "180: the second right after it");
	check(position(bytes, a, 1) == std::array{12.0f, 16.0f, 20.0f}, "180: a position");
	const Material &m = mesh->materials[1];
	check(m.texture == 0x1001 && m.culled && m.writesDepth && m.fogged && !m.translucent && m.uvScale == std::array{13.0f, 14.0f} &&
			  m.color == std::array<std::uint8_t, 4>{0x7F, 0x7F, 0x7F, 0xFF},
		  "180: what a block says of its material");
	// Weighted: two blocks of 2 and 3 weights, their bytes after the blocks and padded to 16.
	constexpr std::uint32_t kTwo = 0x3BA | 1u << 14, kThree = 0x3BA | 2u << 14;
	const Bytes weighted = make180({{kTwo, 4, 2, {5, 6}}, {kThree, 4, 2, {7, 8, 9}}});
	const auto skinned = reader.read(weighted);
	check(skinned && skinned->lists[0].bones == std::vector<std::uint8_t>{5, 6} && skinned->lists[1].bones == std::vector<std::uint8_t>{7, 8, 9} &&
			  skinned->lists[0].format.weights == 2 && skinned->lists[0].vertices == 0x80 + 0x180 * 2 + 16,
		  "180: bones of weighted blocks, then their vertices");
	// FTB2's layout is not this one, and the other way round.
	check(!reader.read(makeMesh(twoLists())) && !parseMesh(bytes), "180 and 140 do not take each other's");
}

void reject180(const std::string &what, ErrorCode code, const std::string &reason, const std::function<void(Bytes &)> &damage,
			   const std::vector<Block180> &blocks = {{kPlain, 4, 3, {}}}) {
	Bytes bytes = make180(blocks);
	damage(bytes);
	const auto mesh = parseMesh180(bytes);
	check(!mesh && mesh.error().code == code && mesh.error().message.contains(reason) && mesh.error().message.starts_with("mesh-180"),
		  "180 " + what + (mesh ? " (parsed)" : ": " + mesh.error().message));
}

void testMesh180Rejects() {
	const auto corrupt = ErrorCode::Corrupt, unsupported = ErrorCode::Unsupported;
	reject180("short", corrupt, "shorter", [](Bytes &b) { b.resize(0x7F); });
	reject180("word 74", unsupported, "not the mesh-180 layout", [](Bytes &b) { put(b, 0x74, 0); });
	reject180("no blocks", corrupt, "count", [](Bytes &b) { put(b, 0x78, 0); });
	reject180("too many blocks", corrupt, "count", [](Bytes &b) { put(b, 0x78, 2); });
	reject180("vertices before the blocks end", corrupt, "vertices start", [](Bytes &b) { put(b, 0x70, 0x100); });
	reject180("vertices after the end", corrupt, "vertices start", [](Bytes &b) { put(b, 0x70, static_cast<std::uint32_t>(b.size() + 1)); });
	reject180("cut in the vertices", corrupt, "outside", [](Bytes &b) { b.resize(b.size() - 1); });
	reject180("count too large", corrupt, "outside", [](Bytes &b) { put(b, 0x80 + 0x128, 12u << 24 | 4u << 16 | 4); });
	reject180("vertex size", corrupt, "vertex size", [](Bytes &b) { put(b, 0x80 + 0x128, 16u << 24 | 4u << 16 | 3); });
	reject180("primitive", unsupported, "primitive", [](Bytes &b) { put(b, 0x80 + 0x128, 12u << 24 | 7u << 16 | 3); });
	reject180("format", unsupported, "not floats", [](Bytes &b) { put(b, 0x80 + 0x12C, 0x100); });
	reject180("flag without weights", corrupt, "flag of weights", [](Bytes &b) { put(b, 0x78, 1u | 4u << 16); });
	reject180("weights without the flag", corrupt, "flag of weights", [](Bytes &b) { put(b, 0x78, 1); }, {{0x3BA, 4, 2, {1}}});
	reject180("room for bones", corrupt, "bones", [](Bytes &b) { put(b, 0x70, 0x80 + 0x180 + 32); }, {{0x3BA, 4, 2, {1}}});
	check(parseMesh180(make180({{kPlain, 4, 3, {}}})).has_value(), "180: vertices that just fit");
}

void testMesh180Damage() {
	std::mt19937 random(5);
	const Bytes mesh = make180({{0x3BA | 1u << 14, 4, 2, {5, 6}}, {kFull, 3, 6, {}}});
	const auto use = [](const Bytes &bytes) {
		if (const auto parsed = parseMesh180(bytes)) {
			for (const DrawList &l : parsed->lists) {
				for (std::size_t i = 0; i < l.count; ++i) {
					(void)vertex(bytes, l, i);
				}
			}
		}
	};
	for (std::size_t size = 0; size < mesh.size(); ++size) {
		use(Bytes(mesh.begin(), mesh.begin() + static_cast<std::ptrdiff_t>(size)));
	}
	for (int n = 0; n < 40000; ++n) {
		Bytes a = mesh;
		for (int k = 0; k < 2; ++k) {
			a[0x6C + random() % (a.size() - 0x6C)] = static_cast<std::byte>(random());
		}
		use(a);
	}
}

}  // namespace

int main() {
	testMesh();
	testVertices();
	testMaterials();
	testMeshRejects();
	testParts();
	testScrolls();
	testDamage();
	testMesh180();
	testMesh180Rejects();
	testMesh180Damage();
	return failures == 0 ? 0 : 1;
}
