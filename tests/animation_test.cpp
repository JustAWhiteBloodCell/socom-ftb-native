#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

#include "convert/pose.h"
#include "formats/names.h"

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

void put(Bytes &bytes, std::size_t at, std::uint32_t value, std::size_t size = 4) {
	for (std::size_t i = 0; i < size; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void putFloat(Bytes &bytes, std::size_t at, float value) { put(bytes, at, std::bit_cast<std::uint32_t>(value)); }

// A clip of 2 frames and 3 seconds, and an empty one. Tracks: 0xA moves and turns, 0xB has one key of each.
Bytes makeClips() {
	Bytes out(0x200);
	put(out, 0x10, 0x20);
	put(out, 0x14, 0x20 + 2 * 0x60);
	put(out, 0x20, 0xE0);
	put(out, 0x24, 0x100);
	put(out, 0x40, 0x2002FC02);
	put(out, 0x44, 0xCAFE);
	putFloat(out, 0x4C, 3);
	put(out, 0x78, 0x5432D7F1);  // number 0x3F1, below bits that are not part of it
	put(out, 0xA0, 0x2000FC00);
	const std::uint32_t tracks[2][4] = {{0xA, 0x110, 0x120, 0x00080006}, {0xB, 0x130, 0x138, 0x00040003}};
	for (std::size_t i = 0; i < 2; ++i) {
		for (std::size_t k = 0; k < 4; ++k) {
			put(out, 0xE0 + 16 * i + 4 * k, tracks[i][k]);
		}
	}
	const auto shorts = [&out](std::size_t at, std::initializer_list<int> values) {
		for (const int v : values) {
			put(out, at, static_cast<std::uint32_t>(v), 2);
			at += 2;
		}
	};
	shorts(0x110, {256, -512, 0, 768, 0, 128});
	shorts(0x120, {0, 0, 0, 32767, 0, 0, 23170, 23170});  // no turn, then a quarter around z
	shorts(0x130, {1, 2, 3});
	shorts(0x138, {-32767, 0, 0, 0});
	return out;
}

void testNames() {
	// The CRC-32 of "123456789" is the well known check value.
	const formats::Names names = formats::parseNames("123456789\r\n\na b\n\x01\xe9\n" + std::string(65, 'x') + "\n" + std::string(64, 'y') + "\nlast");
	check(names.size() == 3 && names.contains(0xCBF43926) && names.at(0xCBF43926) == "123456789", "names");
	const auto has = [&names](const std::string &text) { return std::ranges::any_of(names, [&text](const auto &n) { return n.second == text; }); };
	check(has("last") && has(std::string(64, 'y')), "names: the longest, and a last line without an end");
	check(formats::parseNames("").empty() && formats::parseNames("\n\r\n").empty(), "names: none");
}

void testParse() {
	const Bytes good = makeClips();
	const auto clips = formats::parseAnimations(good);
	check(clips && clips->size() == 1, clips ? "clips" : clips.error().message);
	if (!clips || clips->size() != 1) {
		return;
	}
	const formats::Clip &c = clips->front();
	check(c.hash == 0xCAFE && c.number == 0x3F1 && c.frames == 2 && c.seconds == 3 && c.tracks.size() == 2, "clip");
	check(c.tracks[0].bone == 0xA && c.tracks[0].positions.size() == 2 && c.tracks[0].positions[0] == std::array{1.0f, -2.0f, 0.0f} &&
			  c.tracks[0].positions[1] == std::array{3.0f, 0.0f, 0.5f}, "positions");
	check(c.tracks[0].rotations.size() == 2 && c.tracks[0].rotations[0] == std::array{0.0f, 0.0f, 0.0f, 1.0f}, "rotations");
	check(c.tracks[1].rotations.size() == 1 && c.tracks[1].rotations[0][0] == -1 && c.tracks[1].positions.size() == 1, "one key");

	const auto reject = [&](const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = formats::parseAnimations(bad);
		check(!result && result.error().code == formats::ErrorCode::Corrupt && result.error().message.contains(reason),
			  what + (result ? " (parsed)" : ": " + result.error().message));
	};
	reject("short", "header", [](Bytes &b) { b.resize(0x17); });
	reject("clip list", "clip list", [](Bytes &b) { put(b, 0x14, 0x21); });
	reject("clip list backwards", "clip list", [](Bytes &b) { put(b, 0x10, 0x1000); });
	// Such that the difference still looks like whole clips.
	reject("clip list backwards by 64", "clip list", [](Bytes &b) { put(b, 0x10, 0x20 + 2 * 0x60 + 64); });
	reject("clip list outside", "clip list", [](Bytes &b) { put(b, 0x14, 0x20 + 6 * 0x60); });
	reject("no frames", "length", [](Bytes &b) { put(b, 0x40, 0x2002FC00); });
	reject("no time", "length", [](Bytes &b) { putFloat(b, 0x4C, 0); });
	reject("time backwards", "length", [](Bytes &b) { putFloat(b, 0x4C, -1); });
	reject("endless", "length", [](Bytes &b) { put(b, 0x4C, 0x7F800000); });
	reject("time of an empty clip", "length", [](Bytes &b) { putFloat(b, 0xAC, 1); });
	reject("track count", "track list", [](Bytes &b) { put(b, 0x40, 0x2003FC02); });
	reject("tracks outside", "track list", [](Bytes &b) { put(b, 0x24, 0xFFFFFFF0); });
	reject("tracks uneven", "track list", [](Bytes &b) { put(b, 0x24, 0x104); });
	reject("position keys", "key count", [](Bytes &b) { put(b, 0xEC, 0x00080009); });
	reject("rotation keys", "key count", [](Bytes &b) { put(b, 0xEC, 0x00060006); });
	reject("positions outside", "outside", [](Bytes &b) { put(b, 0xE4, 0x1F6); });
	reject("rotations outside", "outside", [](Bytes &b) { put(b, 0xE8, 0xFFFFFFFF); });
	Bytes tight = good;
	put(tight, 0xE4, 0x1F4);
	check(formats::parseAnimations(tight).has_value(), "positions that just fit");
	std::mt19937 random(4);
	for (int n = 0; n < 40000; ++n) {
		Bytes bytes = good;
		bytes[0x10 + random() % 0xF0] = static_cast<std::byte>(random());
		bytes.resize(random() % 8 == 0 ? random() % bytes.size() : bytes.size());
		(void)formats::parseAnimations(bytes);
	}
}

Matrix moved(float x, float y, float z) {
	Matrix m = formats::node::kIdentity;
	m[12] = x;
	m[13] = y;
	m[14] = z;
	return m;
}

bool near(const Matrix &a, const Matrix &b) {
	return std::ranges::equal(a, b, [](float x, float y) { return std::abs(x - y) < 1e-4f; });
}

bool finite(const std::vector<Matrix> &bones) {
	return bones.size() == 3 && std::ranges::all_of(bones, [](const Matrix &m) { return std::ranges::all_of(m, [](float v) { return std::isfinite(v); }); });
}

// A mesh node turned a quarter around x, a root, a bone 0 (hash A), its child bone 1 (B) and another child bone 2 (C).
formats::Skeleton makeSkeleton() {
	formats::Skeleton s;
	s.nodes = {{1, 0, {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1}}, {2, 0, moved(0, 0, 1)}, {0xA, 1, moved(0, 10, 0)},
			   {0xB, 2, moved(5, 0, 0)}, {0xC, 2, moved(0, 0, 7)}};
	return s;
}

void testPose() {
	const formats::Skeleton s = makeSkeleton();
	const auto none = convert::pose(s, nullptr, 0);
	check(none.size() == 3 && near(none[0], formats::node::kIdentity) && near(none[2], formats::node::kIdentity), "no clip");

	formats::Clip clip{7, 1, 2, 3, {}};
	const auto still = convert::pose(s, &clip, 1);
	check(still.size() == 3 && near(still[1], formats::node::kIdentity), "no tracks: at rest");

	// Frame 0: where it rests. Frame 1: up by 2, a quarter around z.
	const float half = std::sqrt(0.5f);
	clip.tracks = {{0xA, {{0, 10, 0}, {0, 12, 0}}, {{0, 0, 0, 1}, {0, 0, half, half}}}};
	check(near(convert::pose(s, &clip, 0)[1], formats::node::kIdentity), "frame 0");
	const auto one = convert::pose(s, &clip, 1.5f);
	const auto &t = s.nodes[0].rest;
	const auto inMesh = [&](const Matrix &m) { return formats::node::multiply(m, t); };
	// Bone 0 in the space of the mesh node: turned around z, then at (0, 12, 1). It rested at (0, 10, 1).
	const Matrix turn{0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	Matrix posed = turn;
	posed[13] = 12;
	posed[14] = 1;
	Matrix back = formats::node::kIdentity;  // the inverse of the mesh node's turn
	back = {1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
	const Matrix expected = formats::node::multiply(back, formats::node::multiply(moved(0, -10, -1), inMesh(posed)));
	check(near(one[0], expected), "bone 0");
	// A child with no track is carried along: its whole change is its parent's.
	check(near(one[1], one[0]) && near(one[2], one[0]), "children");
	check(near(convert::pose(s, &clip, 4.5f)[0], one[0]) && near(convert::pose(s, &clip, -1.5f)[0], one[0]), "repeats");
	check(near(convert::pose(s, &clip, -0.3f)[0], convert::pose(s, &clip, 2.7f)[0]), "repeats backwards");

	// Halfway: an eighth of a turn and half of the way, and the same from the last frame back to the first.
	const auto before = convert::pose(s, &clip, 0.75f), after = convert::pose(s, &clip, 2.25f);
	Matrix eighth{half, half, 0, 0, -half, half, 0, 0, 0, 0, 1, 0, 0, 11, 1, 1};
	check(near(before[0], formats::node::multiply(back, formats::node::multiply(moved(0, -10, -1), inMesh(eighth)))), "between frames");
	check(near(after[0], before[0]), "from the last frame to the first");
	clip.tracks[0].rotations[1] = {0, 0, -half, -half};
	check(near(convert::pose(s, &clip, 0.75f)[0], before[0]), "the short way round");
	clip.tracks[0].rotations[1] = {0, 0, 3 * half, 3 * half};
	check(near(convert::pose(s, &clip, 1.5f)[0], one[0]), "length does not matter");
	clip.tracks[0].rotations[1] = {0, 0, 0, 0};
	check(finite(convert::pose(s, &clip, 1.5f)), "no rotation at all");

	// Positions of other bones are not used, and the root turns but stays.
	clip.tracks = {{0xB, {{99, 99, 99}}, {{0, 0, 0, 1}}}};
	check(near(convert::pose(s, &clip, 0)[1], formats::node::kIdentity), "bones are rigid");
	clip.tracks = {{2, {{50, 60, 70}}, {{0, 0, 0, 1}}}};
	const Matrix fall = formats::node::multiply(back, formats::node::multiply(moved(0, 0, -1), t));
	check(near(convert::pose(s, &clip, 0)[0], fall), "the root does not travel");
	clip.tracks = {{1, {{50, 60, 70}}, {{0, 1, 0, 0}}}};
	check(near(convert::pose(s, &clip, 0)[0], formats::node::kIdentity), "the mesh node does not move");

	formats::Skeleton flat = s;
	flat.nodes[2].rest = Matrix{};
	flat.nodes[2].rest[15] = 1;
	check(finite(convert::pose(flat, &clip, 0)), "a rest pose without an inverse");
	check(convert::pose({}, &clip, 0).empty(), "no nodes");
}

// One part with one second-table object at 0x100, whose child at 0x200 has the mesh 0x40 and two children, the first
// of which has one itself.
constexpr std::size_t kTop = 0x100, kNodes = 0x200, kStep = 0xE0, kLists = 0x600;

Bytes makeEntry() {
	Bytes out(0x640);
	const auto list = [&out](std::size_t at, std::size_t first, std::size_t count) {
		put(out, at, static_cast<std::uint32_t>(kLists + 4 * first));
		put(out, at + 4, static_cast<std::uint32_t>(kLists + 4 * (first + count)));
	};
	const auto node = [](std::size_t i) { return static_cast<std::uint32_t>(kNodes + kStep * i); };
	const std::uint32_t words[] = {node(0), node(1), node(3), node(2), 0x40};
	for (std::size_t i = 0; i < 5; ++i) {
		put(out, kLists + 4 * i, words[i]);
	}
	list(kTop + 0x50, 0, 1);
	for (std::size_t i = 0; i < 4; ++i) {
		put(out, node(i) + 4, static_cast<std::uint32_t>(0x10 + i));
		for (std::size_t k = 0; k < 16; ++k) {
			putFloat(out, node(i) + 0x10 + 4 * k, k % 5 == 0 ? 1.0f : 0.0f);
		}
		putFloat(out, node(i) + 0x40, static_cast<float>(i));
		list(node(i) + 0x50, i == 0 ? 1 : 3, i == 0 ? 2 : i == 1 ? 1 : 0);
		list(node(i) + 0x9C, 4, i == 0 ? 1 : 0);
	}
	return out;
}

void testSkeleton() {
	const std::vector<formats::Part> parts{{.hash = 0, .kind = 0, .textures = {}, .meshes = {{0x40, 16}}, .secondary = {{0x80, 16}, {kTop, 0x100}}, .scrolls = {}}};
	const auto find = [&](const Bytes &entry, std::size_t mesh) { return formats::findSkeleton(entry, parts, mesh); };
	const auto found = find(makeEntry(), 0x40);
	check(found && *found && (*found)->nodes.size() == 4, found ? "skeleton" : found.error().message);
	if (found && *found && (*found)->nodes.size() == 4) {
		const auto &n = (*found)->nodes;
		check(n[0].hash == 0x10 && n[1].hash == 0x11 && n[2].hash == 0x12 && n[3].hash == 0x13, "children before sisters");
		check(n[1].parent == 0 && n[2].parent == 1 && n[3].parent == 0 && n[2].rest[12] == 2, "parents");
	}
	const auto none = find(makeEntry(), 0x44);
	check(none && !*none, "another mesh");
	const auto reject = [&](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bad = makeEntry();
		damage(bad);
		const auto result = find(bad, 0x40);
		check(!result && result.error().code == formats::ErrorCode::Corrupt, "skeleton " + what);
	};
	reject("child outside", [](Bytes &b) { put(b, kLists, 0x5C0); });
	reject("grandchild outside", [](Bytes &b) { put(b, kLists + 4, 0xFFFFFFF0); });
	reject("grandchild half outside", [](Bytes &b) { put(b, kLists + 4, 0x630); });
	reject("circle", [](Bytes &b) { put(b, kLists + 12, kNodes); });
	reject("matrix", [](Bytes &b) { putFloat(b, kNodes + kStep + 0x1C, 2); });
	reject("list of children", [](Bytes &b) { put(b, kTop + 0x54, 0xFFFFFFF0); });
	reject("list of a bone", [](Bytes &b) { put(b, kNodes + kStep + 0x54, 0xFFFFFFF0); });
	reject("list of meshes", [](Bytes &b) { put(b, kNodes + 0xA0, 0xFFFFFFF0); });
	reject("too many children", [](Bytes &b) {
		put(b, kNodes + 0x50, 0);
		put(b, kNodes + 0x54, 0x600);
	});
	// A chain of as many nodes as a byte can number, and one more.
	Bytes chain = makeEntry();
	for (std::size_t i = 4; i < 257; ++i) {
		const std::size_t at = chain.size() - 0x10 + 0x10, above = i == 4 ? kNodes + 3 * kStep : at - kStep;
		chain.resize(at + kStep);
		std::copy_n(chain.begin() + static_cast<std::ptrdiff_t>(kNodes + 2 * kStep), kStep, chain.begin() + static_cast<std::ptrdiff_t>(at));
		put(chain, at + 0xD8, static_cast<std::uint32_t>(at));
		put(chain, above + 0x50, static_cast<std::uint32_t>(at + 0xD8));
		put(chain, above + 0x54, static_cast<std::uint32_t>(at + 0xDC));
		if (i >= 255) {
			const auto long_ = find(chain, 0x40);
			check(i == 255 ? long_ && *long_ && (*long_)->nodes.size() == 256 : !long_, "a chain of " + std::to_string(i + 1));
		}
	}
	std::mt19937 random(8);
	for (int n = 0; n < 40000; ++n) {
		Bytes bytes = makeEntry();
		for (int k = 0; k < 2; ++k) {
			bytes[0x100 + random() % (bytes.size() - 0x100)] = static_cast<std::byte>(random());
		}
		bytes.resize(random() % 8 == 0 ? random() % bytes.size() : bytes.size());
		if (const auto result = find(bytes, 0x40); result && *result) {
			const auto &nodes = (*result)->nodes;
			for (std::size_t i = 1; i < nodes.size(); ++i) {
				check(nodes[i].parent < i, "a parent comes first");
			}
		}
	}
}

}  // namespace

int main() {
	testNames();
	testParse();
	testPose();
	testSkeleton();
	return failures == 0 ? 0 : 1;
}
