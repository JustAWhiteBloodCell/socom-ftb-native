#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>

#include "formats/scenes.h"
#include "formats/assembly.h"

using namespace socom::formats;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Bytes = std::vector<std::byte>;

void put(Bytes &out, std::size_t at, std::uint32_t value) {
	if (out.size() < at + 4) {
		out.resize(at + 4);
	}
	for (std::size_t i = 0; i < 4; ++i) {
		out[at + i] = static_cast<std::byte>(value >> 8 * i);
	}
}

struct Key {
	std::uint32_t flags = 0;
	float begin = 0, end = 0;
	std::vector<float> floats;
};

constexpr std::size_t kTrack = 0x60, kKeys = kTrack + 0x2C;

// One track at 60, its keys behind some padding, and the list of tracks after it.
Bytes entryOf(const std::vector<Key> &keys, bool curves = false, std::uint32_t shift = 0) {
	Bytes out(kKeys);
	put(out, 4, shift == 0 ? 0x14 : 0x18);
	for (const Key &key : keys) {
		std::size_t at = out.size();
		put(out, at, key.flags);
		put(out, at + 4, std::bit_cast<std::uint32_t>(key.begin));
		put(out, at + 8, std::bit_cast<std::uint32_t>(key.end));
		for (const float value : key.floats) {
			put(out, out.size(), std::bit_cast<std::uint32_t>(value));
		}
	}
	put(out, kTrack + 0x0C, curves ? 0x48 : 0x18);
	put(out, kTrack + 0x10, curves ? 0x48 : 0x18);
	put(out, kTrack + 0x14, curves ? 0x50 : 0x20);
	put(out, kTrack + 0x1C, static_cast<std::uint32_t>(keys.size()));
	put(out, kTrack + 0x20, static_cast<std::uint32_t>(out.size() - kKeys));
	put(out, kTrack + 0x24, kKeys);
	const std::size_t list = out.size();
	put(out, list, kTrack);
	put(out, 0x24 + shift, static_cast<std::uint32_t>(list));
	put(out, 0x28 + shift, static_cast<std::uint32_t>(list + 4));
	return out;
}

bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }

const std::vector<Key> kLines{{3, 1, 2, {10, 20, 30, 1, 2, 3, 0, 0, 0, 1, 0, 0.5f, 0, 0}}, {1, 2, 4, {11, 22, 33, 0, 0, 0}}, {2, 2, 3, {0, 1, 0, 0, 0, 0, 0, 0}}, {0, 3, 3, {}}};

void testTracks() {
	for (const std::uint32_t shift : {0u, 4u}) {
		const auto read = parseMotions(entryOf(kLines, false, shift));
		check(read && read->size() == 1, "one track");
		if (!read || read->empty()) {
			return;
		}
		const Motion &track = read->front();
		check(track.places.size() == 2 && track.turns.size() == 2 && track.length() == 4, "its keys, and how long it is");
		const auto half = track.placeAt(1.5f), before = track.placeAt(0), after = track.placeAt(9);
		check(half && near((*half)[0], 10.5f) && near((*half)[1], 21) && near((*half)[2], 31.5f), "on the way");
		check(before && (*before)[0] == 10 && after && (*after)[2] == 33, "before and after it");
		const auto turned = track.turnAt(1.5f), later = track.turnAt(2.5f);
		check(turned && near((*turned)[0], 0) && near((*turned)[1], std::sin(0.25f)) && near((*turned)[3], std::cos(0.25f)), "turns by half the angle");
		check(later && near((*later)[1], 1) && near((*later)[3], 0), "and from what it is at the next");
	}
	// Of curves: the place by its powers, the rotation by theirs, before what it turns from.
	std::vector<float> floats{9, 9, 9, 9, 9, 9, 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0.7071068f, 0.7071068f, 9, 9, 9, 9, 0, 0.3f, 0.2f, 0, 0, 0, 0, 0, 0, 0, 0, 0};
	const auto curved = parseMotions(entryOf({{3, 0, 2, floats}}, true));
	check(curved && curved->size() == 1, "curves");
	if (curved && !curved->empty()) {
		const auto place = curved->front().placeAt(2);
		check(place && near((*place)[0], 1 + 4 + 12 + 32) && near((*place)[1], 5) && near((*place)[2], 8), "a cubic");
		const auto turn = curved->front().turnAt(1);
		const float s = std::sin(0.5f), c = std::cos(0.5f), r = 0.7071068f;
		check(turn && near((*turn)[0], s * r) && near((*turn)[1], -s * r) && near((*turn)[2], c * r) && near((*turn)[3], c * r), "and a turn");
	}
	check(!Motion{}.placeAt(0) && !Motion{}.turnAt(0) && Motion{}.length() == 0, "no keys");
	// A short key's powers may be large, as long as they reach no farther than any place over the key: a million over a thirtieth of a second.
	std::vector<float> steep = floats;
	steep[9] = 1.2e6f;
	const auto shortKey = parseMotions(entryOf({{3, 0, 1.0f / 30, steep}}, true));
	check(shortKey && shortKey->size() == 1, "a cubic of a short key with large powers");
	if (shortKey && !shortKey->empty()) {
		const auto place = shortKey->front().placeAt(1.0f / 30);
		check(place && std::abs((*place)[0] - (1 + 2.0f / 30 + 3.0f / 900 + 1.2e6f / 27000)) < 1e-3f, "and where it reaches");
	}
	check(!parseMotions(entryOf({{3, 0, 2, steep}}, true)), "the same powers over 2 s go too far");
}

void testHostile() {
	const Bytes good = entryOf(kLines);
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!parseMotions(std::span(good).first(size)), "cut off at " + std::to_string(size));
	}
	Bytes none(0x60);
	check(!parseMotions(none), "a header of no size");
	put(none, 4, 0x14);
	check(parseMotions(none) && parseMotions(none)->empty(), "no tracks");
	const auto with = [&](std::size_t at, std::uint32_t value) {
		Bytes bad = good;
		put(bad, at, value);
		return parseMotions(bad).has_value();
	};
	check(with(0x1000 - 0x1000 + kTrack, 5), "what is not read may be anything");
	check(!with(kTrack + 0x10, 0x1C) && !with(kTrack + 0x10, 0x19) && !with(kTrack + 0x14, 0x50), "sizes of keys");
	check(!with(kTrack + 0x1C, 3) && !with(kTrack + 0x1C, 5) && !with(kTrack + 0x1C, 0xFFFFFFFF), "how many");
	check(!with(kTrack + 0x20, 0x10) && !with(kTrack + 0x20, 0xFFFFFFF0) && !with(kTrack + 0x24, 0x10) && !with(kTrack + 0x24, 0xFFFFFFFF), "where");
	check(!with(kKeys, 4) && !with(kKeys, 0xFFFFFFFF), "flags");
	for (const float value : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f, 1e9f}) {
		check(!with(kKeys + 4, std::bit_cast<std::uint32_t>(value)), "times");
	}
	check(!with(kKeys + 12, std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN())) && !with(kKeys + 4, std::bit_cast<std::uint32_t>(3.5f)), "numbers, and times back");
	check(!with(0x24, 0xFFFFFFFF) && !with(0x28, 0xFFFFFFFF) && !with(0x28, static_cast<std::uint32_t>(good.size() - 2)), "the list");
	std::mt19937 random(3);
	for (int i = 0; i < 3000; ++i) {
		Bytes noise = good;
		for (int k = 0; k < 4; ++k) {
			noise[random() % noise.size()] = static_cast<std::byte>(random());
		}
		if (const auto read = parseMotions(noise)) {
			for (const Motion &track : *read) {
				(void)track.placeAt(1.2f);
				(void)track.turnAt(1.2f);
			}
		}
	}
}

// Three nodes of D4 bytes from 100 on, the second and third below the first, and lists at 400: their children, and meshes at 20 and 30.
Bytes thingOf() {
	Bytes out(0x420);
	for (std::uint32_t i = 0; i < 3; ++i) {
		const std::size_t at = 0x100 + 0x100 * i;
		put(out, at + node::kHash, 70 + i);
		for (std::size_t k = 0; k < 4; ++k) {
			put(out, at + node::kMatrix + 20 * k, std::bit_cast<std::uint32_t>(1.0f));
		}
		put(out, at + node::kMatrix + 48, std::bit_cast<std::uint32_t>(static_cast<float>(i)));
		put(out, at + node::kFlags, i == 2 ? 0 : 1);
		const std::uint32_t children = i == 0 ? 0x400 : 0x408;
		put(out, at + node::kChildren, children);
		put(out, at + node::kChildren + 4, 0x408);
		put(out, at + node::kMeshes, i == 0 ? 0x410 : 0x404 + 4 * i);
		put(out, at + node::kMeshes + 4, i == 0 ? 0x410 : 0x408 + 4 * i);
	}
	put(out, 0x400, 0x200);
	put(out, 0x404, 0x300);
	put(out, 0x408, 0x20);
	put(out, 0x40C, 0x30);
	return out;
}

void testThings() {
	Part part;
	part.meshes = {{0x20, 4}, {0x30, 4}};
	part.secondary = {{0x100, 4}};
	const Bytes good = thingOf();
	const auto things = parseAssemblies(good, {part});
	check(things && things->size() == 1 && things->front().nodes.size() == 3, "a thing");
	if (things && things->size() == 1 && things->front().nodes.size() == 3) {
		const auto &nodes = things->front().nodes;
		const auto &second = nodes[1].hash == 71 ? nodes[1] : nodes[2], &third = nodes[1].hash == 71 ? nodes[2] : nodes[1];
		check(nodes[0].hash == 70 && !nodes[0].above && nodes[0].meshes.empty() && nodes[0].shown, "its first part");
		check(second.hash == 71 && second.above == 0 && second.meshes == std::vector<std::size_t>{0x20} && second.place[12] == 1 && second.shown, "one below");
		check(third.hash == 72 && third.above == 0 && third.meshes == std::vector<std::size_t>{0x30} && !third.shown, "and another, hidden");
	}
	Part other = part;
	other.secondary = {{0x300, 4}, {0x100, 4}};
	const auto two = parseAssemblies(good, {other});
	check(two && two->size() == 2, "two things");
	other.secondary.clear();
	check(parseAssemblies(good, {other}) && parseAssemblies(good, {other})->empty() && parseAssemblies(good, {})->empty(), "none");
	Bytes bare = good;
	put(bare, 0x200 + node::kMeshes + 4, 0x408);
	put(bare, 0x300 + node::kMeshes + 4, 0x40C);
	check(parseAssemblies(bare, {part}) && parseAssemblies(bare, {part})->empty(), "without a mesh");
	for (const auto &[at, value] : std::initializer_list<std::pair<std::size_t, std::uint32_t>>{{0x400, 0x100}, {0x404, 0x200}, {0x400, 0xFFFFFFF0}, {0x400, 0x400}, {0x408, 0x24}, {0x100 + node::kChildren, 0xFFFFFFFF}, {0x100 + node::kChildren + 4, 0xFFFF0000}, {0x200 + node::kMeshes, 0x500}, {0x100 + node::kMatrix + 12, 1}}) {
		Bytes bad = good;
		put(bad, at, value);
		check(!parseAssemblies(bad, {part}), "bad " + std::to_string(at));
	}
	for (std::size_t size = 0; size < 0x410; size += 4) {
		check(!parseAssemblies(std::span(good).first(size), {part}), "cut off");
	}
	std::mt19937 random(5);
	for (int i = 0; i < 2000; ++i) {
		Bytes bad = good;
		bad[0x100 + random() % (bad.size() - 0x100)] = static_cast<std::byte>(random());
		(void)parseAssemblies(bad, {part});
	}
}

}  // namespace

int main() {
	testThings();
	testTracks();
	testHostile();
	return failures == 0 ? 0 : 1;
}
