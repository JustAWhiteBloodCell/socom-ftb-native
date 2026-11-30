// A scene and callsigns that are made here.
#include <bit>
#include <cstdio>
#include <random>
#include <string>

#include "formats/hud_scene.h"

using namespace socom;
using Bytes = std::vector<std::byte>;
using formats::SceneNode;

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

constexpr std::uint32_t kRoot = 0x100, kA = 0x200, kB = 0x300, kC = 0x400, kLists = 0x40;

void node(Bytes &out, std::size_t at, std::uint32_t name, float x, bool shown, std::uint32_t children, std::uint32_t childCount, std::uint32_t meshes, std::uint32_t meshCount) {
	put(out, at + 4, name);
	for (std::size_t i = 0; i < 16; ++i) {
		put(out, at + 0x10 + 4 * i, std::bit_cast<std::uint32_t>(i % 5 == 0 ? 1.0f : 0.0f));
	}
	put(out, at + 0x10 + 4 * 12, std::bit_cast<std::uint32_t>(x));
	put(out, at + 0x98, shown ? 1 : 0);
	put(out, at + 0x50, children);
	put(out, at + 0x54, children + 4 * childCount);
	put(out, at + 0x9C, meshes);
	put(out, at + 0xA0, meshes + 4 * meshCount);
}

// A root with a (which has c) and b.
Bytes make() {
	Bytes out(0x500);
	put(out, kLists, kA);
	put(out, kLists + 4, kB);
	put(out, kLists + 8, kC);
	put(out, kLists + 12, 0x60);  // meshes
	put(out, kLists + 16, 0x70);
	node(out, kRoot, 1, 10, true, kLists, 2, 0, 0);
	node(out, kA, 2, 20, false, kLists + 8, 1, 0, 0);
	node(out, kB, 3, 5, true, 0, 0, kLists + 16, 1);
	node(out, kC, 2, 1, true, 0, 0, kLists + 12, 2);
	return out;
}

std::vector<formats::Part> parts() {
	formats::Part part;
	part.meshes = {{0x60, 16}, {0x70, 16}};
	part.secondary = {{0x480, 8}, {kRoot, 0x100}};
	return {part};
}

}  // namespace

int main() {
	const Bytes good = make();
	const auto scene = formats::parseScene(good, parts(), 1);
	check(scene && scene->size() == 4, scene ? "four nodes" : scene.error().message);
	if (scene && scene->size() == 4) {
		const auto &s = *scene;
		check(s[0].name == 1 && s[1].name == 2 && s[2].name == 2 && s[3].name == 3 && s[2].parent == 1 && s[3].parent == 0, "in order");
		check(s[2].place[12] == 31 && s[3].place[12] == 15, "where they are");
		check(s[0].shown && !s[1].shown && s[2].meshes == std::vector<std::size_t>{0, 1} && s[3].meshes == std::vector<std::size_t>{1}, "what they have");
		const auto find = [&](const std::vector<std::uint32_t> &path) { return formats::findNode(s, path); };
		check(find({}) == &s[0] && find({2}) == &s[1] && find({2, 2}) == &s[2] && find({3}) == &s[3] && find({3, 2}) == nullptr && find({1}) == nullptr && find({2, 3}) == nullptr, "by a path");
	}
	check(formats::findNode({}, {}) == nullptr, "of nothing");
	const auto none = formats::parseScene(good, parts(), 77);
	check(none && none->empty(), "no such object");
	const auto refused = [&](std::size_t at, std::uint32_t value) {
		Bytes bad = good;
		put(bad, at, value);
		return !formats::parseScene(bad, parts(), 1);
	};
	check(refused(kLists, 0x4F0) && refused(kLists, 0xFFFFFFF0) && refused(kRoot + 0x54, 0xFFFFFFF0) && refused(kRoot + 0x54, 0), "children outside");
	check(refused(kLists + 12, 0x64), "a mesh that is none");
	check(refused(kLists + 8, kRoot) && refused(kLists + 4, kRoot), "a circle");
	check(refused(kA + 0x10, 0x7FC00000) && refused(kA + 0x10 + 12, 0x3F800000), "a place that is none");
	std::mt19937 random(3);
	for (int i = 0; i < 20'000; ++i) {
		Bytes bad = good;
		for (int k = 0; k < 1 + i % 3; ++k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
		}
		(void)formats::parseScene(bad, parts(), 1);
		(void)formats::parseCallsigns(bad);
	}
	for (std::size_t n = 0; n < good.size(); ++n) {
		(void)formats::parseScene(std::span(good).first(n), {}, 1);
	}

	Bytes signs(8 + 2 * 0x1BC);
	put(signs, 0, 8);
	put(signs, 4, static_cast<std::uint32_t>(signs.size()));
	put(signs, 8 + 0x20, 0x11);
	put(signs, 8 + 0x24, 0x12);
	put(signs, 8 + 0x1BC + 0x20, 0x21);
	put(signs, 8 + 0x1BC + 0x24, 0x22);
	const auto list = formats::parseCallsigns(signs);
	check(list && list->size() == 2 && (*list)[0].text == 0x11 && (*list)[0].type == 0x12 && (*list)[1].text == 0x21 && (*list)[1].type == 0x22, "callsigns");
	for (const std::size_t n : {0u, 7u, 8u, 100u}) {
		check(!formats::parseCallsigns(std::span(signs).first(n)), "cut callsigns");
	}
	put(signs, 4, 9);
	check(!formats::parseCallsigns(signs), "not whole");
	return failures == 0 ? 0 : 1;
}
