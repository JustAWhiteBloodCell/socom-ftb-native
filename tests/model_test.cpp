#include <zlib.h>

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>

#include "assets/library.h"
#include "game/profile.h"
#include "convert/lighting.h"
#include "formats/bytes.h"
#include "formats/parts.h"

using namespace socom;
namespace fs = std::filesystem;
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

std::size_t up(std::size_t n, std::size_t align) { return (n + align - 1) / align * align; }

// One list of unweighted vertices of 16-bit texture, 8888 color and float position (20 bytes), or without the color (16).
struct MeshSpec {
	std::vector<std::uint32_t> draws;
	std::uint32_t texture = 0;
	bool color = true;
	bool weighted = false;
};

Bytes makeMesh(const MeshSpec &spec) {
	Bytes out(0x80 + 0x140);
	put(out, 0x6C, 0x80);
	put(out, 0x70, 1);
	put(out, 0x78, 0xFFFFFFFF);
	put(out, 0x80, 0x20000000);
	put(out, 0x80 + 0x0C, 0x1D000001);
	put(out, 0x80 + 0x74, spec.texture);
	put(out, 0x80 + 0xFC, 0x80102030);
	putFloat(out, 0x80 + 0x100, 2);
	putFloat(out, 0x80 + 0x104, 4);
	putFloat(out, 0x80 + 0x108, 0.5f);
	putFloat(out, 0x80 + 0x10C, 0.25f);
	std::size_t at = out.size();
	std::uint32_t count = 0;
	put(out, at, 0x12000000 | 0x182 | (spec.color ? 7u << 2 : 0u) | (spec.weighted ? 1u << 9 : 0u));
	for (const std::uint32_t draw : spec.draws) {
		put(out, at += 4, 0x04000000 | draw);
		count += draw & 0xFFFF;
	}
	put(out, at + 4, 0x0B000000);
	at = up(at + 8, 64) + (spec.weighted ? 4 : 0);
	for (std::uint32_t i = 0; i < count; ++i) {
		std::size_t v = at;
		if (spec.weighted) {
			put(out, v, 0x40000080);  // one weight, then u
			put(out, v + 4, 0x8000);  // v
		} else {
			put(out, v, 0x80004000);
		}
		v += spec.weighted ? 8 : 4;
		if (spec.color) {
			put(out, v, 0xFF000000 | i);
			v += 4;
		}
		for (std::size_t axis = 0; axis < 3; ++axis) {
			putFloat(out, v + 4 * axis, static_cast<float>(10 * i + axis));
		}
		at = v + 12;
	}
	return out;
}

// An 8x8 texture of format 0 whose pixels are all one color.
Bytes makeTexture(std::uint32_t hash, std::uint32_t color, std::uint32_t mode) {
	Bytes out(0x30 + 128);
	put(out, 0x08, hash);
	put(out, 0x0C, 0x30);
	put(out, 0x10, 0);
	put(out, 0x14, 8 | 8 << 16);
	put(out, 0x18, 8);
	put(out, 0x24, mode << 24);
	for (std::size_t i = 0x30; i < out.size(); i += 4) {
		put(out, i, color | color << 16);
	}
	return out;
}

// An entry of one part. Order: texture table, textures, mesh table, meshes, empty second table.
Bytes makeEntry(const std::vector<Bytes> &textures, const std::vector<Bytes> &meshes) {
	Bytes out(0x50);
	put(out, 0, 1);
	put(out, 8, 0xC);
	const auto table = [&](const std::vector<Bytes> &objects, std::size_t header) {
		const std::size_t start = out.size();
		out.resize(start + 4 * objects.size());
		put(out, 0xC + header, static_cast<std::uint32_t>(start));
		put(out, 0xC + header + 4, static_cast<std::uint32_t>(out.size()));
		put(out, 0xC + header + 8, static_cast<std::uint32_t>(out.size()));
		for (std::size_t i = 0; i < objects.size(); ++i) {
			out.resize(up(out.size(), 16));
			put(out, start + 4 * i, static_cast<std::uint32_t>(out.size()));
			out.insert(out.end(), objects[i].begin(), objects[i].end());
		}
	};
	table(textures, 0x38);
	table(meshes, 0x28);
	out.resize(up(out.size(), 4));
	table({}, 0x18);
	out.resize(up(out.size() + 16, 16));
	put(out, 4, static_cast<std::uint32_t>(out.size()));
	return out;
}

// The same, with a world that draws the first mesh where it is and the second one placed twice. Two
// nodes have the third, one of them hidden.
Bytes makeLevel(const std::vector<Bytes> &textures, const std::vector<Bytes> &meshes) {
	Bytes out = makeEntry(textures, meshes);
	put(out, 0xC, 0xABCD);
	const auto word = [&out](std::size_t at) { return formats::le32(out, at); };
	const std::uint32_t first = word(word(0xC + 0x28)), second = word(word(0xC + 0x28) + 4);
	const auto at = [](std::size_t n) { return static_cast<std::uint32_t>(n); };
	// The second table, with the world's parent.
	const std::size_t table = out.size(), parent = table + 16, world = parent + 0x70, region = up(world + 0x164, 16);
	put(out, 0xC + 0x18, at(table));
	put(out, 0xC + 0x1C, at(table + 4));
	put(out, 0xC + 0x20, at(table + 4));
	put(out, table, at(parent));
	put(out, parent + 0x50, at(parent + 0x60));
	put(out, parent + 0x54, at(parent + 0x64));
	put(out, parent + 0x60, at(world));
	put(out, world + 4, 0xABCD);
	put(out, world + 0x158, 1);
	put(out, world + 0x160, at(region - world));
	put(out, region + 0x20, 0x40);
	put(out, region + 0x24, 0x58);
	put(out, region + 0x28, 0x60);
	put(out, region + 0x40 + 12, 2);
	put(out, region + 0x40 + 20, 1);
	put(out, region + 0x58, first);
	for (std::size_t i = 0; i < 2; ++i) {
		const std::size_t p = region + 0x60 + 0x60 * i;
		for (std::size_t k = 0; k < 16; ++k) {
			putFloat(out, p + 4 * k, k % 5 == 0 ? 1.0f : 0.0f);
		}
		putFloat(out, p + 0x30, 1000.0f * static_cast<float>(i + 1));
		put(out, p + 0x40, second);
		put(out, p + 0x44, 0xFFFFFFFF);
	}
	out.resize(up(region + 0x120, 16));
	const std::uint32_t third = word(word(0xC + 0x28) + 8);
	const std::size_t lists = out.size(), nodes = up(lists + 12, 16);
	put(out, world + 0x50, at(lists));
	put(out, world + 0x54, at(lists + 8));
	put(out, lists + 8, third);
	for (std::size_t i = 0; i < 2; ++i) {
		const std::size_t node = nodes + 0xE0 * i;
		put(out, lists + 4 * i, at(node));
		for (std::size_t k = 0; k < 16; ++k) {
			putFloat(out, node + 0x10 + 4 * k, k % 5 == 0 ? 1.0f : 0.0f);
		}
		putFloat(out, node + 0x40, 500);
		put(out, node + 0x98, i == 0 ? 1 : 0);
		put(out, node + 0x9C, at(lists + 8));
		put(out, node + 0xA0, at(lists + 12));
		put(out, node + 0xD0, 0xFFFFFFFF);
	}
	out.resize(nodes + 0x1C0);
	put(out, 4, at(out.size()));
	return out;
}

Bytes makeZdb(const std::vector<std::pair<std::string, Bytes>> &entries) {
	Bytes data, out(0xC8 + 0x58 * entries.size());
	for (std::size_t i = 0; i < entries.size(); ++i) {
		const Bytes &entry = entries[i].second;
		const std::size_t at = 0xC8 + 0x58 * i;
		std::memcpy(out.data() + at, "thing", 5);
		std::memcpy(out.data() + at + 0x40, entries[i].first.data(), 4);
		put(out, at + 0x48, static_cast<std::uint32_t>(data.size()));
		put(out, at + 0x4C, static_cast<std::uint32_t>(entry.size()));
		put(out, at + 0x50, static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(entry.data()), entry.size())));
		data.insert(data.end(), entry.begin(), entry.end());
		data.resize(up(data.size(), 64));
	}
	out.resize(up(out.size(), 64));
	const std::size_t start = out.size();
	out.insert(out.end(), data.begin(), data.end());
	put(out, 0x00, 0xC8);
	put(out, 0x04, 0x58);
	put(out, 0x08, 7);
	put(out, 0x0C, 1);
	put(out, 0x10, static_cast<std::uint32_t>(start));
	put(out, 0x14, static_cast<std::uint32_t>(data.size()));
	put(out, 0xC4, static_cast<std::uint32_t>(entries.size()));
	return out;
}

// A disc with the files in its root directory, and more in the directory SUB.
Bytes makeDisc(const std::vector<std::pair<std::string, Bytes>> &files, const std::vector<std::pair<std::string, Bytes>> &below = {}) {
	Bytes out(22 * 2048);
	for (const std::size_t sector : {16u, 17u}) {
		out[sector * 2048] = static_cast<std::byte>(sector == 16 ? 1 : 255);
		std::memcpy(out.data() + sector * 2048 + 1, "CD001", 5);
	}
	put(out, 16 * 2048 + 128, 2048);
	std::size_t cursor = 16 * 2048 + 156;
	const auto record = [&](std::string_view name, std::size_t sector, std::size_t size, unsigned flags) {
		const std::size_t length = up(33 + name.size(), 2);
		out[cursor] = static_cast<std::byte>(length);
		put(out, cursor + 2, static_cast<std::uint32_t>(sector));
		put(out, cursor + 10, static_cast<std::uint32_t>(size));
		out[cursor + 25] = static_cast<std::byte>(flags);
		out[cursor + 32] = static_cast<std::byte>(name.size());
		std::memcpy(out.data() + cursor + 33, name.data(), name.size());
		cursor += length;
	};
	record(std::string_view("\0", 1), 20, 2048, 2);
	cursor = 20 * 2048;
	record(std::string_view("\0", 1), 20, 2048, 2);
	record("\1", 20, 2048, 2);
	const auto add = [&](const std::vector<std::pair<std::string, Bytes>> &list) {
		for (const auto &[name, data] : list) {
			record(name, out.size() / 2048, data.size(), 0);
			out.insert(out.end(), data.begin(), data.end());
			out.resize(up(out.size(), 2048));
		}
	};
	add(files);
	record("SUB", 21, 2048, 2);
	cursor = 21 * 2048;
	record(std::string_view("\0", 1), 21, 2048, 2);
	record("\1", 20, 2048, 2);
	add(below);
	return out;
}

convert::Model build(const MeshSpec &spec) {
	const Bytes object = makeMesh(spec);
	const auto mesh = formats::parseMesh(object);
	check(mesh.has_value(), mesh ? "" : mesh.error().message);
	convert::Model model;
	if (mesh) {
		convert::append(model, object, *mesh);
	}
	return model;
}

void testLight() {
	formats::Universe u;
	u.lights[0] = {{0, 2, 0}, {1, 0, 0}};
	u.lights[1] = {{10, 0, 0}, {0, 1, 0}};
	u.ambient = {0.2f, 0.2f, 0.4f};
	const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
	using Rgb = std::array<std::uint8_t, 3>;
	// 51, 51 and 102 are left as they are by white.
	check(convert::light(u, {0, -5, 0}, white, 1) == Rgb{51, 51, 102}, "ambient only");
	check(convert::light(u, {0, 5, 0}, white, 1) == Rgb{255, 51, 102}, "one light, full, and no more than 255");
	check(convert::light(u, {100, 0, 0}, white, 0.5f) == Rgb{51, 179, 102}, "half brightness");
	check(convert::light(u, {3, 0, 4}, white, 0.4f) == Rgb{51, 112, 102}, "at an angle");  // 51 and 0.6 of 102
	check(convert::light(u, {3, 0, 4}, {0, 128, 255, 9}, 0) == Rgb{0, 25, 102}, "material and no brightness");
	check(convert::light(u, {0, 0, 0}, white, 1) == Rgb{51, 51, 102}, "no normal");
	u.lights[0].direction = {0, 0, 0};
	check(convert::light(u, {0, 5, 0}, white, 1) == Rgb{51, 51, 102}, "no direction");

	u.lights[0].direction = {0, 2, 0};
	// The same through a model. Formats with normals: plain, with a color, weighted with a color.
	struct Case {
		std::uint32_t format;
		std::size_t stride, normal;
		bool lit;
	};
	for (const Case &c : {Case{0x1A2, 20, 4, true}, Case{0x1BE, 24, 8, false}, Case{0x3BE, 28, 12, true}}) {
		Bytes object = makeMesh({{0x40003}});
		put(object, 0x80 + 0x140, 0x12000000 | c.format);
		object.resize(object.size() + 64);
		const std::size_t first = formats::parseMesh(object)->lists[0].vertices;
		const bool colored = (c.format & 0x1C) != 0;
		for (std::size_t i = 0; i < 3; ++i) {
			if (colored) {
				put(object, first + c.stride * i + c.normal - 4, 0x01020304);
			}
			put(object, first + c.stride * i + c.normal, i == 0 ? 0x004000 : 0xC000);  // up, then down
		}
		const auto mesh = formats::parseMesh(object);
		for (const formats::Universe *universe : std::initializer_list<const formats::Universe *>{nullptr, &u}) {
			convert::Model model;
			convert::append(model, object, *mesh, universe);
			const bool shone = c.lit && universe != nullptr;
			const std::array<std::uint8_t, 4> own = colored ? std::array<std::uint8_t, 4>{4, 3, 2, 1} : std::array<std::uint8_t, 4>{0x10, 0x20, 0x30, 0x80};
			const std::array<std::uint8_t, 4> up{255, 51, 102, 255}, down{51, 51, 102, 255};
			check(model.vertices[0].color == (shone ? up : own) && model.vertices[1].color == (shone ? down : own), "lit model " + std::to_string(c.format));
			// Upside down, the other one is lit.
			const convert::Matrix over{1, 0, 0, 0, 0, -1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};
			convert::Model turned;
			convert::append(turned, object, *mesh, universe, {}, &over);
			const bool moves = mesh->lists[0].bones.empty();
			check(turned.vertices[0].color == (shone ? (moves ? down : up) : own) && turned.vertices[1].color == (shone ? (moves ? up : down) : own), "lit as it is turned " + std::to_string(c.format));
		}
	}
}

void testUniverse() {
	Bytes good(0xB0);
	put(good, 4, 0x40);
	for (std::size_t i = 0; i < 21; ++i) {
		const std::size_t at = 0x40 + 16 * (i / 3) + 4 * (i % 3);
		putFloat(good, at, i < 9 ? static_cast<float>(i + 1) : static_cast<float>(i) / 32);
	}
	const auto u = formats::parseUniverse(good);
	check(u && u->lights[0].direction == std::array{-1.0f, -2.0f, -3.0f} && u->lights[1].direction == std::array{-4.0f, -5.0f, -6.0f}, "directions");
	check(u && u->lights[0].color[0] == 9.0f / 32 && u->lights[1].color[2] == 14.0f / 32 && u->ambient[1] == 19.0f / 32, "colors");
	const auto reject = [&](const std::string &what, std::size_t at, std::uint32_t value) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::parseUniverse(bad), what);
	};
	reject("layout", 4, 0x44);
	reject("color above 1", 0x70, 0x3F800001);
	reject("color below 0", 0x84, 0xBF000000);
	reject("ambient not a number", 0xA8, 0x7FC00000);
	reject("direction infinite", 0x50, 0x7F800000);
	Bytes flat = good;
	for (std::size_t i = 0; i < 12; i += 4) {
		put(flat, 0x40 + i, 0);
	}
	check(!formats::parseUniverse(flat), "no direction");
	Bytes third = good;
	put(third, 0x90, 0xBF800000);
	check(formats::parseUniverse(third).has_value(), "the third light does not matter");
	check(u && !u->fog, "no fog");
	Bytes misty = good;
	misty.resize(0x200 + 0x1B8);
	put(misty, 0x180, 0x200);
	for (std::size_t i = 0; i < 3; ++i) {
		putFloat(misty, 0x200 + 0x160 + 4 * i, 0.25f * static_cast<float>(i));
	}
	putFloat(misty, 0x200 + 0x1AC, 900);
	putFloat(misty, 0x200 + 0x1B0, 1000);
	putFloat(misty, 0x200 + 0x1B4, 300);
	const auto fog = formats::parseUniverse(misty);
	check(fog && fog->fog && fog->fog->color == std::array{0.0f, 0.25f, 0.5f} && fog->fog->start == 300 && fog->fog->end == 900, "fog");
	const auto clear = [&](const std::string &what, const std::function<void(Bytes &)> &change) {
		Bytes changed = misty;
		change(changed);
		const auto result = formats::parseUniverse(changed);
		check(result && !result->fog, what);
	};
	clear("object outside", [](Bytes &b) { put(b, 0x180, 0x201); });
	clear("object far outside", [](Bytes &b) { put(b, 0x180, 0xFFFFFFFF); });
	clear("fog that is cut", [](Bytes &b) { b.pop_back(); });
	clear("fog color", [](Bytes &b) { putFloat(b, 0x360, 1.5f); });
	clear("fog before the camera", [](Bytes &b) { putFloat(b, 0x3B4, -1); });
	clear("fog that ends where it starts", [](Bytes &b) { putFloat(b, 0x3B4, 900); });
	clear("fog without an end", [](Bytes &b) { put(b, 0x3AC, 0x7F800000); });
	clear("fog that is no number", [](Bytes &b) { put(b, 0x3AC, 0x7FC00000); });
	good.pop_back();
	check(!formats::parseUniverse(good), "cut");

	// FTB1's: the same lights, from 10 on.
	Bytes first(0x80);
	put(first, 4, 0x10);
	for (std::size_t i = 0; i < 21; ++i) {
		const std::size_t at = 0x10 + 16 * (i / 3) + 4 * (i % 3);
		putFloat(first, at, i < 9 ? static_cast<float>(i + 1) : static_cast<float>(i) / 32);
	}
	const auto f = formats::parseUniverse(first);
	check(f && f->lights[0].direction == std::array{-1.0f, -2.0f, -3.0f} && f->lights[1].color[2] == 14.0f / 32 && f->ambient[1] == 19.0f / 32 && !f->fog,
		  "lights that start at 10");
	first.resize(0x7F);
	check(!formats::parseUniverse(first), "lights from 10, cut");
	check(!formats::parseUniverse(Bytes(4)), "no word 4");
	Bytes firstMisty(0x80);
	put(firstMisty, 4, 0x10);
	putFloat(firstMisty, 0x10, 1);
	putFloat(firstMisty, 0x20, 1);
	firstMisty.resize(0x2E0 + 0x1B8);
	put(firstMisty, 0x150, 0x2E0);
	putFloat(firstMisty, 0x2E0 + 0x160, 0.5f);
	putFloat(firstMisty, 0x2E0 + 0x1AC, 800);
	putFloat(firstMisty, 0x2E0 + 0x1B4, 300);
	const auto firstFog = formats::parseUniverse(firstMisty);
	check(firstFog && firstFog->fog && firstFog->fog->color[0] == 0.5f && firstFog->fog->start == 300 && firstFog->fog->end == 800, "fog from the word at 150");
	put(firstMisty, 0x150, 0x2E1);
	check(formats::parseUniverse(firstMisty) && !formats::parseUniverse(firstMisty)->fog, "fog of the first, its object outside");
}

void testModel() {
	using Indices = std::vector<std::uint32_t>;
	check(build({{0x40005}}).indices == Indices{0, 1, 2, 2, 1, 3, 2, 3, 4}, "strip");
	check(build({{0x30006}}).indices == Indices{0, 1, 2, 3, 4, 5}, "triangles");
	check(build({{0x50005}}).indices == Indices{0, 1, 2, 0, 2, 3, 0, 3, 4}, "fan");
	check(build({{0x40004, 0x40003}}).indices == Indices{0, 1, 2, 2, 1, 3, 4, 5, 6}, "each strip starts over");
	check(build({{0x40002, 0x40003}}).indices == Indices{2, 3, 4}, "a strip too short for a triangle");
	check(build({{0x40001, 0x50000, 0x40003}}).indices == Indices{1, 2, 3}, "strips of one and no vertices");
	const auto lines = build({{0x10002, 0x40003}});
	check(lines.indices == Indices{2, 3, 4} && lines.otherPrimitives == 1, "lines are left out and counted");
	check(build({{0x10002}}).batches.empty(), "nothing to draw");

	const auto model = build({{0x40003}, 77});
	check(model.vertices.size() == 3 && model.batches.size() == 1 && model.batches[0].count == 3 && model.batches[0].material.texture == 77, "batch");
	check(model.vertices[2].position == std::array{20.0f, 21.0f, 22.0f}, "position");
	check(model.vertices[1].color == std::array<std::uint8_t, 4>{1, 0, 0, 255}, "vertex color");
	// u 0.5 times 2 plus 0.5; v 1 times 4 plus 0.25.
	check(model.vertices[0].uv == std::array{1.5f, 4.25f}, "uv scale and offset");
	const std::array<std::uint8_t, 4> own{0x10, 0x20, 0x30, 0x80};
	check(build({{0x40003}, 0, false}).vertices[0].color == own, "material color");
	const auto skinned = build({{0x40003}, 0, true, true});
	check(skinned.vertices[1].position == std::array{10.0f, 11.0f, 12.0f}, "weighted position");

	// Turned a quarter around y, doubled, moved and tinted.
	const Bytes placed = makeMesh({{0x40003}});
	convert::Model moved;
	formats::Placement placement{.matrix = {0, 0, -2, 0, 0, 2, 0, 0, 2, 0, 0, 0, 100, 200, 300, 1}, .mesh = 0, .color = {128, 255, 0, 7}};
	convert::append(moved, placed, *formats::parseMesh(placed));
	convert::append(moved, placed, *formats::parseMesh(placed), placement);
	check(moved.vertices.size() == 6 && moved.vertices[2].position == std::array{20.0f, 21.0f, 22.0f}, "the first stays");
	// (20, 21, 22) becomes (2*22 + 100, 2*21 + 200, -2*20 + 300).
	check(moved.vertices[5].position == std::array{144.0f, 242.0f, 260.0f}, "placed position");
	check(moved.vertices[5].color == std::array<std::uint8_t, 4>{1, 0, 0, 255} && moved.vertices[4].color == std::array<std::uint8_t, 4>{0, 0, 0, 255}, "placed color");
	check(moved.batches.size() == 2 && moved.batches[1].first == 3 && !moved.batches[1].cut, "placed batch");
	placement.cut = true;
	convert::append(moved, placed, *formats::parseMesh(placed), placement);
	check(moved.batches.size() == 3 && !moved.batches[0].cut && moved.batches[2].cut, "only its own batches are cut");

	// Two bones: one moves by 100, the other by 10. Weights are 128ths and need not add up.
	Bytes jointed = makeMesh({{0x40003}, 0, true, true});
	const std::size_t start = formats::parseMesh(jointed)->lists[0].vertices;
	put(jointed, 0x80 + 0x140, 0x12000000 | 0x182 | 7u << 2 | 1u << 9 | 1u << 14);
	jointed[start - 4] = std::byte{1};
	jointed[start - 3] = std::byte{0};
	for (std::size_t i = 0; i < 3; ++i) {
		jointed[start + 24 * i] = std::byte{64};
		jointed[start + 24 * i + 1] = static_cast<std::byte>(i == 0 ? 64 : 32);
	}
	const auto shift = [](float x) {
		convert::Matrix m = formats::node::kIdentity;
		m[12] = x;
		return m;
	};
	const std::vector<convert::Matrix> bones{shift(100), shift(10)};
	convert::Model skin;
	convert::append(skin, jointed, *formats::parseMesh(jointed), nullptr, bones);
	// Half of (x + 10) plus half, or a quarter, of (x + 100).
	check(skin.vertices[0].position == std::array{55.0f, 1.0f, 2.0f}, "skinned");
	check(skin.vertices[1].position == std::array{0.75f * 10 + 5 + 25, 0.75f * 11, 0.75f * 12}, "weights are not made to add up");
	convert::Model few;
	convert::append(few, jointed, *formats::parseMesh(jointed), nullptr, std::span(bones).first(1));
	check(few.vertices[0].position == std::array{50.0f, 1.0f, 2.0f}, "a bone that is not there does not move");
	convert::Model plain;
	const Bytes rigid = makeMesh({{0x40003}});
	convert::append(plain, rigid, *formats::parseMesh(rigid), nullptr, bones);
	check(plain.vertices[2].position == std::array{20.0f, 21.0f, 22.0f}, "unweighted vertices stay");

	// Carried: what has no weights is put there, and what has them is not.
	const convert::Matrix carried = shift(1000);
	convert::Model worn;
	convert::append(worn, rigid, *formats::parseMesh(rigid), nullptr, {}, &carried);
	convert::append(worn, jointed, *formats::parseMesh(jointed), nullptr, bones, &carried);
	check(worn.vertices[2].position == std::array{1020.0f, 21.0f, 22.0f} && worn.vertices[3].position == std::array{55.0f, 1.0f, 2.0f}, "carried");

	// Not posed: as many vertices, with what poses them later.
	std::vector<convert::Unposed> unposed;
	convert::appendUnposed(unposed, jointed, *formats::parseMesh(jointed), true, 7, 3);
	convert::appendUnposed(unposed, jointed, *formats::parseMesh(jointed), true, std::nullopt, 3);
	convert::appendUnposed(unposed, rigid, *formats::parseMesh(rigid), false, 7, 3);
	check(unposed.size() == 9 && unposed[0].position == std::array{0.0f, 1.0f, 2.0f}, "unposed");
	check(unposed.size() == 9 && unposed[1].weights == std::array{0.5f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f} && unposed[1].bones[0] == 8 && unposed[1].bones[1] == 7, "its bones in the palette");
	check(unposed.size() == 9 && unposed[4].weights[0] == 1 && unposed[4].weights[1] == 0 && unposed[4].bones[0] == 0, "no bones: it stays");
	check(unposed.size() == 9 && unposed[7].weights[0] == 1 && unposed[7].bones[0] == 3 && !unposed[7].lit && unposed[7].uv == plain.vertices[1].uv && unposed[7].color == plain.vertices[1].color, "no weights: its place");

	convert::Model two;
	for (int i = 0; i < 2; ++i) {
		const Bytes object = makeMesh({{0x40003}});
		convert::append(two, object, *formats::parseMesh(object));
	}
	check(two.indices == Indices{0, 1, 2, 3, 4, 5} && two.batches.size() == 2 && two.batches[1].first == 3, "two meshes");
}

Bytes makeUniverse(float ambient) {
	Bytes out(0xB0);
	put(out, 4, 0x40);
	for (std::size_t i = 0; i < 12; i += 4) {
		putFloat(out, 0x40 + i, 1);
		putFloat(out, 0x50 + i, 1);
		putFloat(out, 0xA0 + i, ambient);
	}
	out.resize(0x200 + 0x1B8);
	put(out, 0x180, 0x200);
	putFloat(out, 0x3AC, 900);
	return out;
}

// Which light a disc's files are lit by: their directory's, or else the first.
void testLights() {
	const fs::path work = fs::current_path() / "model_test_lights";
	fs::remove_all(work);
	fs::create_directories(work);
	const Bytes model = makeEntry({}, {makeMesh({{0x40003}})});
	const Bytes level = makeLevel({}, {makeMesh({{0x40003}}), makeMesh({{0x40003}}), makeMesh({{0x40003}})});
	const auto open = [&](const char *name, const Bytes &disc) {
		const fs::path image = work / name;
		std::ofstream(image, std::ios::binary).write(reinterpret_cast<const char *>(disc.data()), static_cast<std::streamsize>(disc.size()));
		auto library = assets::Library::open(image.string(), std::move(*cache::Store::open(work / "cache")), game::Ftb2().assets());
		check(library.has_value(), library ? "" : library.error().message);
		return library;
	};
	const auto lights = [](auto &library, const std::string &file, std::size_t index) {
		const auto asset = (*library)->load(file, index);
		return asset ? asset->lights : "failed";
	};
	const Bytes one = makeZdb({{"UNIV", makeUniverse(0.1f)}, {"ASST", model}, {"ISLE", level}}), other = makeZdb({{"ASST", model}});
	if (auto both = open("both.iso", makeDisc({{"A.ZDB;1", one}}, {{"X.ZDB;1", other}, {"Y.ZDB;1", one}}))) {
		check(lights(both, "A.ZDB", 1) == "A.ZDB" && lights(both, "SUB/Y.ZDB", 1) == "SUB/Y.ZDB", "its own directory's");
		check(lights(both, "SUB/X.ZDB", 0) == "SUB/Y.ZDB", "from another file there");
		check(lights(both, "A.ZDB", 2).empty(), "a level has none");
		const auto here = (*both)->load("A.ZDB", 2), model_ = (*both)->load("A.ZDB", 1);
		check(here && here->fog && here->fog->end == 900 && model_ && !model_->fog, "a level has its directory's fog");
	}
	if (auto lone = open("lone.iso", makeDisc({{"A.ZDB;1", one}}, {{"X.ZDB;1", makeZdb({{"ISLE", level}})}}))) {
		const auto there = (*lone)->load("SUB/X.ZDB", 0);
		check(there && !there->fog, "but not another directory's");
	}
	if (auto first = open("first.iso", makeDisc({{"A.ZDB;1", one}}, {{"X.ZDB;1", other}}))) {
		check(lights(first, "SUB/X.ZDB", 0) == "A.ZDB", "the first on the disc");
	}
	if (auto none = open("none.iso", makeDisc({{"A.ZDB;1", other}}))) {
		check(lights(none, "A.ZDB", 0).empty(), "no lights on the disc");
	}
	fs::remove_all(work);
}

// Where the objects that come early are drawn: after the regions that come first, if any.
void testEarly() {
	const fs::path work = fs::current_path() / "model_test_early";
	fs::remove_all(work);
	fs::create_directories(work);
	for (const bool flagged : {false, true}) {
		Bytes level = makeLevel({}, {makeMesh({{0x40003}}), makeMesh({{0x40003}}), makeMesh({{0x40003}})});
		const auto word = [&level](std::size_t at) { return formats::le32(level, at); };
		const std::size_t parent = word(word(0xC + 0x18)), world = word(word(parent + 0x50)), lists = word(world + 0x50);
		// The second node is shown too, at 700, and comes early.
		put(level, level.size() - 0xE0 + 0x98, 1);
		putFloat(level, level.size() - 0xE0 + 0x40, 700);
		put(level, world + 0x110, static_cast<std::uint32_t>(lists + 4));
		put(level, world + 0x114, static_cast<std::uint32_t>(lists + 8));
		put(level, world + word(world + 0x160), flagged ? 4 : 0);
		const Bytes disc = makeDisc({{"A.ZDB;1", makeZdb({{"ISLE", level}})}});
		const fs::path image = work / "disc.iso";
		std::ofstream(image, std::ios::binary).write(reinterpret_cast<const char *>(disc.data()), static_cast<std::streamsize>(disc.size()));
		auto library = assets::Library::open(image.string(), std::move(*cache::Store::open(work / "cache")), game::Ftb2().assets());
		const auto asset = library ? (*library)->load("A.ZDB", 0) : std::unexpected(library.error());
		check(asset && asset->objects == 2 && asset->model.vertices.size() == 15, "early objects");
		if (asset && asset->model.vertices.size() == 15) {
			const auto x = [&](std::size_t mesh) { return asset->model.vertices[3 * mesh].position[0]; };
			check(flagged ? x(0) == 0 && x(1) == 1000 && x(3) == 700 && x(4) == 500 : x(0) == 700 && x(1) == 0 && x(4) == 500, "place of early objects");
		}
	}
	fs::remove_all(work);
}

// A level's objects that its directory's actions hide.
void testActions() {
	const fs::path work = fs::current_path() / "model_test_actions";
	fs::remove_all(work);
	fs::create_directories(work);
	Bytes actions(0x18 + 100);
	for (const auto &[at, value] : {std::pair<std::size_t, std::uint32_t>{0, 0x14}, {4, 0x18}, {8, 0x18}, {0x14, 0x18}, {0x18 + 8, 0x777}, {0x18 + 0x58, 0x08000000}}) {
		put(actions, at, value);
	}
	Bytes level = makeLevel({}, {makeMesh({{0x40003}}), makeMesh({{0x40003}}), makeMesh({{0x40003}})});
	// The shown one of the two nodes, which end the entry.
	put(level, level.size() - 0x1C0 + 4, 0x777);
	const Bytes disc = makeDisc({{"A.ZDB;1", makeZdb({{"ISLE", level}})}, {"B.ZDB;1", makeZdb({{"ACTN", actions}})}, {"C.ZDB;1", makeZdb({{"ACTN", Bytes(8)}})}},
								{{"X.ZDB;1", makeZdb({{"ISLE", level}})}});
	const fs::path image = work / "disc.iso";
	std::ofstream(image, std::ios::binary).write(reinterpret_cast<const char *>(disc.data()), static_cast<std::streamsize>(disc.size()));
	auto library = assets::Library::open(image.string(), std::move(*cache::Store::open(work / "cache")), game::Ftb2().assets());
	check(library.has_value(), library ? "" : library.error().message);
	if (library) {
		const auto start = (*library)->load("A.ZDB", 0), all = (*library)->load("A.ZDB", 0, std::nullopt, false), other = (*library)->load("SUB/X.ZDB", 0);
		check(start && start->objects == 0 && start->hidden == 2 && start->refused.size() == 1, "hidden, and a bad entry reported");
		check(all && all->objects == 1 && all->hidden == 1 && all->refused.empty(), "everything");
		check(other && other->objects == 1, "another directory's");
	}
	if (library) {
		library->reset();
	}
	fs::remove_all(work);
}

std::uint8_t red(const assets::Asset &asset, std::uint32_t hash) {
	const auto it = asset.textures.find(hash);
	return it == asset.textures.end() ? 1 : it->second.picture.rgba[0];
}

void testLibrary() {
	const fs::path work = fs::current_path() / "model_test_work";
	fs::remove_all(work);
	fs::create_directories(work);
	// Hash 1 is in the entry, in its file and in another file; 2 not in the entry; 3 only elsewhere; 4 nowhere.
	const auto mesh = [](std::uint32_t texture) { return makeMesh({{0x40003}, texture}); };
	const Bytes first = makeEntry({makeTexture(1, 31, 2)}, {mesh(1), mesh(2), mesh(3), mesh(4), mesh(4), mesh(0)});
	const Bytes second = makeEntry({makeTexture(1, 0, 2), makeTexture(2, 31, 5)}, {});
	const Bytes elsewhere = makeEntry({makeTexture(1, 0, 2), makeTexture(2, 0, 2), makeTexture(3, 31, 4)}, {mesh(1)});
	Bytes broken = makeEntry({}, {mesh(0), mesh(0)});
	const std::size_t secondMesh = formats::parseParts(broken)->at(0).meshes[1].offset;
	put(broken, secondMesh + 0x6C, 0);
	const Bytes disc = makeDisc({{"A.ZDB;1", makeZdb({{"ASST", elsewhere}})},
								 {"B.ZDB;1", makeZdb({{"SKIP", first}, {"ASST", second}, {"ISLE", first}, {"ASST", broken}, {"ISLE", makeLevel({makeTexture(1, 31, 2)}, {mesh(1), mesh(1), mesh(4)})}})},
								 {"C.BIN;1", Bytes(8)}});
	const fs::path image = work / "disc.iso";
	std::ofstream(image, std::ios::binary).write(reinterpret_cast<const char *>(disc.data()), static_cast<std::streamsize>(disc.size()));
	auto store = cache::Store::open(work / "cache");
	auto opened = assets::Library::open(image.string(), std::move(*store), game::Ftb2().assets());
	check(opened.has_value(), opened ? "" : opened.error().message);
	if (!opened) {
		return;
	}
	assets::Library &library = **opened;
	check(library.files() == std::vector<std::string>{"A.ZDB", "B.ZDB"}, "files");
	const auto entries = library.entries("B.ZDB");
	check(entries && entries->size() == 4 && (*entries)[1].index == 2 && (*entries)[1].type == "ISLE" && (*entries)[1].name == "thing", "entries");
	const auto asset = library.load("B.ZDB", 2);
	check(asset.has_value(), asset ? "" : asset.error().message);
	if (asset) {
		check(asset->meshes == 6 && asset->model.batches.size() == 6 && asset->textures.size() == 3 && asset->missingTextures == 1, "asset");
		check(red(*asset, 1) == 255, "the entry's own texture first");
		check(red(*asset, 2) == 255 && asset->textures.at(2).blend == 5, "then its file's");
		check(red(*asset, 3) == 255 && asset->textures.at(3).blend == 4, "then the disc's");
		check(asset->refused.size() == 1 && asset->refused.begin()->second == 1, "a missing texture is reported once");
	}
	const std::size_t misses = library.store().misses();
	check(misses == 3, "converted once each");
	check(library.load("B.ZDB", 2) && library.store().misses() == misses && library.store().hits() == 3, "again, from the cache");
	const auto one = library.load("B.ZDB", 2, 1);
	check(one && one->meshes == 6 && one->model.batches.size() == 1 && one->textures.size() == 1 && one->textures.contains(2), "one mesh");
	const auto past = library.load("B.ZDB", 2, 9);
	check(past && past->model.batches.empty(), "no such mesh");
	const auto partial = library.load("B.ZDB", 3);
	check(partial && partial->model.batches.size() == 1 && partial->refused.size() == 1, "a bad mesh does not take the others along");
	check(!library.load("B.ZDB", 0) && !library.load("B.ZDB", 5) && !library.load("D.ZDB", 0) && !library.entries("D.ZDB"), "not there");
	check(!library.entries("C.BIN"), "not a ZDB");
	const auto level = library.load("B.ZDB", 4);
	check(level.has_value(), level ? "" : level.error().message);
	if (level) {
		check(level->meshes == 3 && level->placements == 2 && level->objects == 1 && level->hidden == 1 && level->model.vertices.size() == 12 && level->missingTextures == 1,
			  "level");
		check(level->model.vertices.size() == 12 && level->model.vertices[0].position[0] == 0 && level->model.vertices[3].position[0] == 1000 &&
				  level->model.vertices[6].position[0] == 2000 && level->model.vertices[9].position[0] == 500, "level placements");
	}
	if (level && level->model.batches.size() == 4) {
		const auto &b = level->model.batches;
		check(b[0].listed && !b[1].listed && !b[2].listed && !b[3].listed, "listed");
		// Every block here has an alpha of 0.
		check(drawnLate(*level, b[0]) && !drawnLate(*level, b[1]) && !drawnLate(*level, b[3]), "drawn late");
		assets::Asset changed = *level;
		changed.model.batches[0].material.secondGroup = true;
		check(!drawnLate(changed, changed.model.batches[0]), "not of a second group");
		changed.model.batches[0].material.secondGroup = changed.model.batches[0].material.translucent = false;
		changed.textures.at(1).translucent = false;
		check(!drawnLate(changed, changed.model.batches[0]), "not if solid");
		changed.textures.at(1).translucent = true;
		check(drawnLate(changed, changed.model.batches[0]), "by its texture");
	}
	const auto single = library.load("B.ZDB", 4, 1);
	check(single && single->model.vertices.size() == 3 && single->model.vertices[0].position[0] == 0 && single->placements == 0, "one mesh of a level");
	opened->reset();
	fs::remove_all(work);
}

}  // namespace

int main() {
	testLight();
	testUniverse();
	testModel();
	testEarly();
	testLights();
	testActions();
	testLibrary();
	return failures == 0 ? 0 : 1;
}
