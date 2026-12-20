#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <string>

#include "convert/motion.h"
#include "formats/actions.h"
#include "formats/animset.h"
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
	putFloat(out, 0x54, 12.5f);
	putFloat(out, 0x5C, 0.4f);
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
	const auto parsed = formats::parseAnimations(good);
	check(parsed && parsed->clips.size() == 1 && parsed->blends.empty(), parsed ? "clips" : parsed.error().message);
	if (!parsed || parsed->clips.size() != 1) {
		return;
	}
	const formats::Clip &c = parsed->clips.front();
	check(c.hash == 0xCAFE && c.number == 0x3F1 && c.distance == 12.5f && c.fade == 0.4f && c.repeats && !c.ofBlend && c.frames == 2 && c.seconds == 3 && c.tracks.size() == 2, "clip");
	check(c.tracks[0].bone == 0xA && c.tracks[0].positions.size() == 2 && c.tracks[0].positions[0] == std::array{1.0f, -2.0f, 0.0f} &&
			  c.tracks[0].positions[1] == std::array{3.0f, 0.0f, 0.5f}, "positions");
	check(c.tracks[0].rotations.size() == 2 && c.tracks[0].rotations[0] == std::array{0.0f, 0.0f, 0.0f, 1.0f}, "rotations");
	check(c.tracks[1].rotations.size() == 1 && c.tracks[1].rotations[0][0] == -1 && c.tracks[1].positions.size() == 1, "one key");
	// Of two clips with one number the later plays, and a clip of a blend never does.
	formats::Animations two{.clips = {c, c, c}, .blends = {}};
	two.clips[1].hash = 0xBEEF;
	two.clips[2].ofBlend = true;
	check(formats::clipOf(two, 0x3F1) == 1u && !formats::clipOf(two, 0x3F2), "the later clip with a number");
	const std::vector<std::string> disc{"PSP_GAME/USRDIR/RUN/AUX_MZAN.ZDB", "PSP_GAME/USRDIR/RUN/aux_szan.zdb", "PSP_GAME/USRDIR/RUN/AUX_VZAN.ZDB",
										"PSP_GAME/USRDIR/RUN/AUX_GZAN.ZDB", "PSP_GAME/USRDIR/RUN/XAUX_GZAN.ZDB"};
	check(formats::boundClipFiles(disc) == std::vector<std::string>{"PSP_GAME/USRDIR/RUN/AUX_GZAN.ZDB", "PSP_GAME/USRDIR/RUN/aux_szan.zdb"},
		  "the general and the single player clips, in that order");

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
	reject("tracks but no frames and no time", "length", [](Bytes &b) {
		put(b, 0x40, 0x2002FC00);
		putFloat(b, 0x4C, 0);
	});
	reject("time of an empty clip", "length", [](Bytes &b) { putFloat(b, 0xAC, 1); });
	reject("distance", "distance", [](Bytes &b) { putFloat(b, 0x54, -1); });
	reject("fade", "fade", [](Bytes &b) { putFloat(b, 0x5C, -0.1f); });
	reject("endless fade", "fade", [](Bytes &b) { put(b, 0x5C, 0x7F800000); });
	reject("no distance", "distance", [](Bytes &b) { put(b, 0x54, 0x7FC00000); });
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

// The clips of makeClips, and the empty one has a blend of three clips from 0x200: one that the first two share.
Bytes makeBlend() {
	Bytes out = makeClips();
	out.resize(0x380);
	put(out, 0x80 + 0x1C, 0x200);
	put(out, 0x80 + 0x24, 0xB1E4D);
	put(out, 0x80 + 0x58, 0xFFFFFC2A);
	put(out, 0x200, 0xD1D1D1D1);
	put(out, 0x204, 3);
	const auto part = [&out](std::size_t i, std::uint32_t clip, float lowest, float highest) {
		put(out, 0x210 + 12 * i, clip);
		putFloat(out, 0x214 + 12 * i, lowest);
		putFloat(out, 0x218 + 12 * i, highest);
	};
	part(0, 0x260, 0, 20);
	part(1, 0x2C0, 10, 40);
	part(2, 0x260, 40, 65);
	for (const std::size_t at : {0x260u, 0x2C0u}) {
		std::copy_n(out.begin() + 0x20, 0x60, out.begin() + static_cast<std::ptrdiff_t>(at));
		put(out, at + 0x24, static_cast<std::uint32_t>(at));
	}
	return out;
}

void testBlends() {
	const Bytes good = makeBlend();
	const auto parsed = formats::parseAnimations(good);
	check(parsed && parsed->clips.size() == 3 && parsed->blends.size() == 1, parsed ? "blends" : parsed.error().message);
	if (!parsed || parsed->blends.size() != 1 || parsed->blends[0].parts.size() != 3) {
		return;
	}
	const formats::Blend &blend = parsed->blends[0];
	check(blend.hash == 0xB1E4D && blend.number == 0x2A, "blend");
	check(blend.parts[0].clip == blend.parts[2].clip && blend.parts[1].lowest == 10 && blend.parts[1].highest == 40, "blend: parts");
	check(parsed->clips[blend.parts[0].clip].hash == 0x260 && parsed->clips[blend.parts[1].clip].hash == 0x2C0 && parsed->clips[1].ofBlend &&
			  !parsed->clips[0].ofBlend, "blend: clips");
	const auto reject = [&](const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = formats::parseAnimations(bad);
		check(!result && result.error().code == formats::ErrorCode::Corrupt && result.error().message.contains(reason),
			  "blend: " + what + (result ? " (parsed)" : ": " + result.error().message));
	};
	reject("outside", "outside", [](Bytes &b) { put(b, 0x9C, 0x341); });
	reject("far outside", "outside", [](Bytes &b) { put(b, 0x9C, 0xFFFFFFF0); });
	reject("no clips", "number of clips", [](Bytes &b) { put(b, 0x204, 0); });
	reject("too many clips", "number of clips", [](Bytes &b) { put(b, 0x204, 4); });
	reject("clip outside", "clip of a blend", [](Bytes &b) { put(b, 0x210, 0x321); });
	reject("clip far outside", "clip of a blend", [](Bytes &b) { put(b, 0x210, 0xFFFFFFF0); });
	reject("an empty clip", "clip of a blend", [](Bytes &b) { put(b, 0x210, 0x80); });
	reject("a broken clip", "track list", [](Bytes &b) { put(b, 0x280, 0x2003FC02); });
	reject("endless", "speeds", [](Bytes &b) { put(b, 0x230, 0x7F800000); });
	reject("no number", "speeds", [](Bytes &b) { put(b, 0x214, 0x7FC00000); });
	reject("no range", "speeds", [](Bytes &b) {
		put(b, 0x204, 1);
		putFloat(b, 0x214, 20);
	});
	reject("lowest falls", "speeds", [](Bytes &b) { putFloat(b, 0x220, -1); });
	reject("highest falls", "speeds", [](Bytes &b) {
		put(b, 0x204, 2);
		putFloat(b, 0x224, 19);
	});
	reject("a gap", "speeds", [](Bytes &b) { putFloat(b, 0x22C, 41); });
	// Many clips with the same tracks would need far more memory than the entry has bytes.
	reject("shared tracks", "shared", [](Bytes &b) {
		const std::uint32_t at = static_cast<std::uint32_t>(b.size());
		put(b, 0x10, at);
		put(b, 0x14, at + 64 * 0x60);
		b.resize(at + 64 * 0x60);
		for (std::size_t i = 0; i < 64; ++i) {
			std::copy_n(b.begin() + 0x20, 0x60, b.begin() + static_cast<std::ptrdiff_t>(at + 0x60 * i));
		}
		const std::uint32_t tracks = static_cast<std::uint32_t>(b.size());
		b.resize(tracks + 200 * 16);
		for (std::uint32_t i = 0; i < 200; ++i) {
			put(b, tracks + 16 * i + 4, 0x110);
			put(b, tracks + 16 * i + 8, 0x120);
			put(b, tracks + 16 * i + 12, 0x00040003);
		}
		for (std::size_t i = 0; i < 64; ++i) {
			put(b, at + 0x60 * i, tracks);
			put(b, at + 0x60 * i + 4, tracks + 200 * 16);
			put(b, at + 0x60 * i + 0x20, 0x20C8FC02);
		}
	});
	std::mt19937 random(6);
	for (int n = 0; n < 40000; ++n) {
		Bytes bytes = good;
		for (int k = 0; k < 2; ++k) {
			bytes[0x80 + random() % (bytes.size() - 0x80)] = static_cast<std::byte>(random());
		}
		bytes.resize(random() % 8 == 0 ? random() % bytes.size() : bytes.size());
		if (const auto result = formats::parseAnimations(bytes)) {
			for (const formats::Blend &b : result->blends) {
				for (const float speed : {-1.0f, 0.0f, 15.0f, 40.0f, 1e9f}) {
					const auto shares = convert::mix(*result, b, speed);
					check(!shares.empty(), "blend: something to play");
					(void)convert::turnsPerSecond(shares, speed);
				}
			}
		}
	}
}

// Two kinds, actions A1 (number 5) and A2 (7), styles 50 (0) and 51 (1). Kind 0 has a plain record for A1 and one with
// both styles for A2; kind 1 shares the second one and has nothing for A1.
Bytes makeSet() {
	Bytes out(0x1C0);
	put(out, 0x00, 0x80);
	put(out, 0x04, 0xA0);
	put(out, 0x80, 0xC0DE);
	put(out, 0x90, 0xC0DF);
	const auto table = [&out](std::size_t header, std::uint32_t at, std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> nodes) {
		put(out, header, at);
		put(out, header + 4, 1);  // one bucket
		put(out, header + 8, static_cast<std::uint32_t>(nodes.size()));
		std::size_t node = at + 12;
		for (const auto &[key, value] : nodes) {
			put(out, node + 8, key);
			put(out, node + 12, value);
			node += 16;
		}
	};
	table(0x18, 0x100, {{5u << 16, 0xA0}, {7u << 16, 0xB0}, {7u << 16 | 1, 0xB0}});  // to 13C
	table(0x40, 0x13C, {{0xA1, 5}, {0xA2, 7}});                                       // to 168
	table(0x54, 0x168, {{0x50, 0}, {0x51, 1}});                                       // to 194
	put(out, 0xA4, 0xFFFF0123);
	put(out, 0xAC, 0xFF017F6D);  // the count of a record without styles is not read
	put(out, 0xB0, 0x194);
	put(out, 0xB4, 0xFFFF0200);
	put(out, 0xBC, 0xFF82);  // two, and the bit that is not part of it
	put(out, 0x194, 0x5B02FF00);
	put(out, 0x198, 0xFFFF0200);
	putFloat(out, 0x19C, 0.25f);
	put(out, 0x1A0, 0xFFFF0201);
	putFloat(out, 0x1A4, 0.75f);
	put(out, 0x1A8, 0x5B01FF01);
	put(out, 0x1AC, 0xFFFF0202);
	putFloat(out, 0x1B0, 1);
	out.resize(0x1B4);
	return out;
}

void testSet() {
	const auto parsed = formats::parseAnimationSet(makeSet());
	check(parsed.has_value(), parsed ? "set" : parsed.error().message);
	if (!parsed) {
		return;
	}
	const formats::AnimationSet &set = *parsed;
	check(set.kinds == std::vector<std::uint32_t>{0xC0DE, 0xC0DF} && set.records.size() == 2 && set.uses.size() == 3, "set: sizes");
	const auto *plain = set.find(0, 0xA1), *styled = set.find(0, 0xA2);
	check(plain != nullptr && plain->clip == 0x123 && plain->styles.empty(), "set: plain record");
	check(styled != nullptr && styled->clip == 0x200 && styled->styles.size() == 2, "set: record with styles");
	check(set.find(1, 0xA2) == styled && set.find(1, 0xA1) == nullptr && set.find(2, 0xA1) == nullptr && set.find(0, 0xA3) == nullptr, "set: find");
	if (plain == nullptr || styled == nullptr) {
		return;
	}
	const auto only = set.choices(*plain, 0x51);
	check(only.size() == 1 && only[0].clip == 0x123, "set: no styles");
	const auto first = set.choices(*styled, 0x50), second = set.choices(*styled, 0x51), other = set.choices(*styled, 0x99);
	check(first.size() == 2 && first[0].clip == 0x200 && first[1].clip == 0x201 && first[1].weight == 0.75f, "set: style");
	check(second.size() == 1 && second[0].clip == 0x202, "set: second style");
	check(other.size() == 2 && other[0].clip == 0x200, "set: a style that is missing");
	check(formats::pick(first, 0) == 0x200 && formats::pick(first, 0.24f) == 0x200 && formats::pick(first, 0.26f) == 0x201 &&
			  formats::pick(first, 1) == 0x201 && formats::pick(only, 0.5f) == 0x123, "set: pick");
	// The weights are not scaled to their sum: a roll past it takes the last clip, and a first weight of 0 takes a roll of 0.
	const std::vector<formats::AnimationSet::Choice> light{{1, 0}, {2, 0.25f}, {3, 0.5f}};
	check(formats::pick(light, 0) == 1 && formats::pick(light, 0.25f) == 2 && formats::pick(light, 0.6f) == 3 && formats::pick(light, 0.9f) == 3,
		  "set: pick by running sum");
	// A style not listed falls back to style 0 wherever it is, and without style 0 to the record's own clip.
	const formats::AnimationSet::Record later{.clip = 7, .styles = {{.number = 1, .choices = {{8, 1}}}, {.number = 0, .choices = {{9, 1}}}}};
	const formats::AnimationSet::Record without{.clip = 7, .styles = {{.number = 1, .choices = {{8, 1}}}}};
	const auto zero = set.choices(later, 0x99), own = set.choices(without, 0x99);
	check(zero.size() == 1 && zero[0].clip == 9 && own.size() == 1 && own[0].clip == 7, "set: fallback to style 0, then the record's clip");
}

void testSetHostile() {
	const Bytes good = makeSet();
	const auto reject = [&](const std::string &what, const std::string &reason, const std::function<void(Bytes &)> &damage) {
		Bytes bad = good;
		damage(bad);
		const auto result = formats::parseAnimationSet(bad);
		check(!result && result.error().code == formats::ErrorCode::Corrupt && result.error().message.contains(reason),
			  "set: " + what + (result ? " (parsed)" : ": " + result.error().message));
	};
	reject("short", "header", [](Bytes &b) { b.resize(0x7F); });
	reject("kinds backwards", "kinds", [](Bytes &b) { put(b, 0x00, 0xB0); });
	reject("kinds outside", "kinds", [](Bytes &b) { put(b, 0x04, 0x1C0); });
	reject("part of a kind", "kinds", [](Bytes &b) { put(b, 0x04, 0x98); });
	reject("uses outside", "uses outside", [](Bytes &b) { put(b, 0x18, 0x1B5); });
	reject("many buckets", "actions outside", [](Bytes &b) { put(b, 0x44, 0xFFFFFFFF); });
	reject("many nodes", "styles outside", [](Bytes &b) { put(b, 0x5C, 0xFFFFFFFF); });
	reject("a node too many", "uses outside", [](Bytes &b) { put(b, 0x20, 12); });
	reject("key twice", "key twice", [](Bytes &b) { put(b, 0x13C + 12 + 16 + 8, 0xA1); });
	reject("kind", "kind of a use", [](Bytes &b) { put(b, 0x100 + 12 + 8, 5u << 16 | 2); });
	reject("kind past a byte", "kind of a use", [](Bytes &b) { put(b, 0x100 + 12 + 8, 5u << 16 | 0x100); });
	reject("record outside", "record outside", [](Bytes &b) { put(b, 0x100 + 12 + 12, 0x1A5); });
	reject("record far outside", "record outside", [](Bytes &b) { put(b, 0x100 + 12 + 12, 0xFFFFFFF0); });
	reject("style outside", "style outside", [](Bytes &b) { put(b, 0xB0, 0x1B1); });
	reject("too many styles", "style outside", [](Bytes &b) { put(b, 0xBC, 3); });
	reject("style without a name", "style number", [](Bytes &b) { put(b, 0x1A8, 0x5B01FF02); });
	reject("style twice", "style number", [](Bytes &b) { put(b, 0x1A8, 0x5B01FF00); });
	reject("no choices", "choices", [](Bytes &b) { put(b, 0x1A8, 0x5B00FF01); });
	reject("choices outside", "choices", [](Bytes &b) { put(b, 0x1A8, 0x5B02FF01); });
	for (const float weight : {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
		reject("weight", "weight", [weight](Bytes &b) { putFloat(b, 0x1B0, weight); });
	}
	// Many records with the same styles would need far more memory than the entry has bytes.
	reject("shared styles", "shared", [](Bytes &b) {
		const std::uint32_t uses = 0x200, records = 0x600;
		b.resize(0x1000);
		put(b, 0x18, uses);
		put(b, 0x1C, 0);
		put(b, 0x20, 64);
		for (std::uint32_t i = 0; i < 64; ++i) {
			put(b, uses + 16 * i + 8, (5 + i) << 16);
			put(b, uses + 16 * i + 12, records + 16 * i);
			put(b, records + 16 * i, 0xC00);
			put(b, records + 16 * i + 12, 1);
		}
		put(b, 0xC00, 0x5B00FF00 | 100 << 16);
		for (std::uint32_t i = 0; i < 100; ++i) {
			putFloat(b, 0xC08 + 8 * i, 1);
		}
	});
	std::mt19937 random(5);
	for (int n = 0; n < 40000; ++n) {
		Bytes bytes = good;
		bytes[random() % bytes.size()] = static_cast<std::byte>(random());
		bytes.resize(random() % 8 == 0 ? random() % bytes.size() : bytes.size());
		if (const auto set = formats::parseAnimationSet(bytes)) {
			for (const auto &record : set->records) {
				(void)formats::pick(set->choices(record, 0x51), 0.5f);
			}
		}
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
	s.nodes = {{1, 0, {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1}, std::nullopt}, {2, 0, moved(0, 0, 1), std::nullopt}, {0xA, 1, moved(0, 10, 0), 0},
			   {0xB, 2, moved(5, 0, 0), 1}, {0xC, 2, moved(0, 0, 7), 2}};
	return s;
}

void testWeapon() {
	const formats::Skeleton s = makeSkeleton();
	const std::uint32_t weapon = 0x6933A7E6;  // as tracks call it
	formats::Clip with{7, 1, 2, 2, 0, 0, true, false, {}};
	with.tracks.push_back({weapon, {{1, 2, 3}, {3, 2, 3}}, {{0, 0, 0, 1}}});
	formats::Clip turned{8, 2, 1, 1, 0, 0, true, false, {}};
	turned.tracks.push_back({weapon, {{5, 0, 0}}, {{0, 0, 0.70710678f, 0.70710678f}}});
	const formats::Clip without{9, 3, 1, 1, 0, 0, true, false, {}};
	const auto of = [&](const formats::Clip &clip, float turns) {
		const convert::Share all{&clip, 1};
		return convert::localPose(s, std::span(&all, 1), turns);
	};
	check(near(convert::placeOf(of(with, 0.25f).weapon), moved(2, 2, 3)), "the weapon's place between frames");
	check(!of(without, 0).weapon.moved && near(convert::placeOf(of(without, 0).weapon), formats::node::kIdentity), "a clip without a weapon");
	const std::array<convert::Share, 2> both{{{&with, 0.75f}, {&turned, 0.25f}}};
	check(std::abs(convert::placeOf(convert::localPose(s, both, 0).weapon)[12] - 2) < 1e-4f, "a mix of two");
	const auto a = of(with, 0), b = of(turned, 0);
	const Matrix half = convert::placeOf(convert::fade(a, b, 0.5f).weapon);
	check(std::abs(half[12] - 3) < 1e-4f && std::abs(half[0] - std::cos(0.7853982f)) < 1e-4f && std::abs(half[1] - std::sin(0.7853982f)) < 1e-4f, "faded");
	check(near(convert::placeOf(convert::fade(a, of(without, 0), 1).weapon), moved(1, 2, 3)), "into a clip without it, it stays");
	check(near(convert::placeOf(convert::fade(of(without, 0), b, 0.5f).weapon), convert::placeOf(b.weapon)), "out of one, it is there at once");

	// Where the nodes are: at rest, and as a clip has the first bone.
	const auto rest = convert::places(s, {});
	check(rest.size() == 5 && near(rest[0], s.nodes[0].rest) && std::abs(rest[3][12] - 5) < 1e-4f, "places at rest");
	formats::Clip raise{10, 4, 1, 1, 0, 0, true, false, {}};
	raise.tracks.push_back({0xA, {{0, 20, 0}}, {{0, 0, 0.70710678f, 0.70710678f}}});
	const auto up = convert::places(s, of(raise, 0));
	// The first bone's x is the mesh node's y, which is z outside: it is turned a quarter around x.
	check(std::abs(up[2][14] - 20) < 1e-4f && std::abs(up[3][14] - 25) < 1e-4f && std::abs(up[3][12]) < 1e-4f, "places in a pose");
}

void testPose() {
	const formats::Skeleton s = makeSkeleton();
	const auto none = convert::pose(s, nullptr, 0);
	check(none.size() == 3 && near(none[0], formats::node::kIdentity) && near(none[2], formats::node::kIdentity), "no clip");

	formats::Clip clip{7, 1, 2, 3, 0, 0, true, false, {}};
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
	check(near(convert::pose(flat, nullptr, 0)[0], formats::node::kIdentity), "a rest pose without an inverse, at rest");
	check(convert::pose({}, &clip, 0).empty(), "no nodes");
}

void testMix() {
	const formats::Skeleton s = makeSkeleton();
	const float half = std::sqrt(0.5f);
	formats::Animations all;
	// A stands; B is a quarter around z and 4 up, over two frames; both for bone 0.
	all.clips.push_back({1, 1, 2, 2, 10, 0, true, true, {{0xA, {{0, 10, 0}}, {{0, 0, 0, 1}}}}});
	all.clips.push_back({2, 1, 2, 1, 20, 0, true, true, {{0xA, {{0, 14, 0}, {0, 18, 0}}, {{0, 0, half, half}}}}});
	all.clips.push_back({3, 1, 2, 4, 0, 0, true, true, {}});
	all.blends.push_back({9, 1, {{0, 0, 20}, {1, 10, 40}, {2, 40, 65}}});
	const formats::Blend &blend = all.blends[0];
	const auto one = [&](float speed, std::size_t clip) {
		const auto shares = convert::mix(all, blend, speed);
		return shares.size() == 1 && shares[0].clip == &all.clips[clip] && shares[0].weight == 1;
	};
	check(one(-5, 0) && one(0, 0) && one(9.9f, 0) && one(20, 1) && one(39.9f, 1) && one(40, 2) && one(65, 2) && one(1000, 2), "mix: one clip");
	const auto shares = convert::mix(all, blend, 12.5f);
	check(shares.size() == 2 && shares[0].clip == &all.clips[0] && shares[0].weight == 0.75f && shares[1].clip == &all.clips[1] && shares[1].weight == 0.25f, "mix: two");
	const auto start = convert::mix(all, blend, 10);
	check(start.size() == 2 && start[0].weight == 1 && start[1].weight == 0, "mix: where the second starts");
	check(std::abs(convert::turnsPerSecond(shares, 12.5f) - (0.75f * 1.25f + 0.25f * 0.625f)) < 1e-6f, "mix: turns");
	check(convert::turnsPerSecond(convert::mix(all, blend, 50), 50) == 0.25f, "mix: turns in place");
	check(convert::turnsPerSecond({}, 1) == 0, "mix: no turns");

	const std::vector<convert::Share> first{{&all.clips[0], 1}}, second{{&all.clips[1], 1}}, even{{&all.clips[0], 0.5f}, {&all.clips[1], 0.5f}};
	check(near(convert::pose(s, second, 0.5f)[0], convert::pose(s, &all.clips[1], 0.5f)[0]), "mix: one is the clip");
	check(near(convert::pose(s, second, 1.5f)[0], convert::pose(s, second, 0.5f)[0]) && near(convert::pose(s, second, -0.5f)[0], convert::pose(s, second, 0.5f)[0]), "mix: turns repeat");
	// Halfway between: an eighth of a turn, and at the second frame 14 up, between 10 and 18.
	formats::Clip between{4, 1, 2, 1, 0, 0, true, false, {{0xA, {{0, 14, 0}}, {{0, 0, std::sin(0.3926991f), std::cos(0.3926991f)}}}}};
	check(near(convert::pose(s, even, 0.5f)[0], convert::pose(s, &between, 0)[0]), "mix: halfway");
	all.clips[1].tracks[0].rotations[0] = {0, 0, -3 * half, -3 * half};
	check(near(convert::pose(s, even, 0.5f)[0], convert::pose(s, &between, 0)[0]), "mix: the short way, and lengths do not matter");
	// Unequal weights, and one that does not know the bone.
	const std::vector<convert::Share> most{{&all.clips[0], 0.25f}, {&all.clips[1], 0.75f}}, lacking{{&all.clips[2], 0.5f}, {&all.clips[1], 0.5f}};
	const auto high = convert::pose(s, most, 0)[0], low = convert::pose(s, even, 0)[0];
	formats::Clip weighed{5, 1, 2, 1, 0, 0, true, false, {{0xA, {{0, 0.25f * 10 + 0.75f * 14, 0}}, {{0, 0, 0.75f * half, 0.25f + 0.75f * half}}}}};
	check(near(high, convert::pose(s, &weighed, 0)[0]) && !near(high, low), "mix: weights matter");
	formats::Clip slow = all.clips[1];
	slow.seconds = 3;
	check(near(convert::pose(s, &slow, 0.3f)[0], convert::pose(s, second, 0.1f)[0]), "mix: seconds are turns of the length");
	check(near(convert::pose(s, lacking, 0.5f)[0], convert::pose(s, second, 0.5f)[0]), "mix: a clip without the bone");
	const std::vector<convert::Share> none{{&all.clips[2], 1}};
	check(near(convert::pose(s, none, 0)[0], formats::node::kIdentity), "mix: no clip has the bone");
	check(near(convert::pose(s, std::span<const convert::Share>{}, 3)[0], formats::node::kIdentity), "mix: nothing");
}

// Where the first bone is, along y: every clip below moves only that.
float height(const convert::Motion &motion) { return motion.shown.nodes.size() > 2 ? motion.shown.nodes[2].position[1] : -1; }

bool close(float a, float b) { return std::abs(a - b) < 1e-4f; }

void testMotion() {
	using convert::Animation;
	const formats::Skeleton s = makeSkeleton();
	const auto clip = [](std::uint32_t number, std::size_t frames, float seconds, float distance, float fade, bool repeats, float at, float by) {
		formats::Clip out{number, number, frames, seconds, distance, fade, repeats, false, {}};
		formats::Track track{0xA, {}, {{0, 0, 0, 1}}};
		for (std::size_t i = 0; i < frames; ++i) {
			track.positions.push_back({0, at + by * static_cast<float>(i), 0});
		}
		out.tracks.push_back(std::move(track));
		return out;
	};
	formats::Animations all;
	all.clips = {clip(1, 4, 2, 0, 0.2f, true, 0, 0), clip(2, 4, 4, 0, 0.4f, true, 100, 0), clip(3, 5, 1, 0, 0.5f, false, 200, 10),
				 clip(4, 4, 1, 10, 9, true, 300, 0), clip(5, 4, 1, 20, 9, true, 400, 0), clip(6, 1, 1, 0, 0, false, 500, 0), clip(7, 4, 4, 0, 0, true, 600, 10)};
	all.blends.assign(3, {9, 9, {{3, 0, 20}, {4, 10, 40}}});
	const Animation stand{false, 0}, lie{false, 1}, once{false, 2}, backwards{false, 2, true}, walk{true, 0}, shortest{false, 5};
	check(convert::repeats(all, stand) && convert::repeats(all, walk) && !convert::repeats(all, once) && convert::repeats(all, {true, 2}), "motion: repeats");

	convert::Motion m;
	convert::step(all, s, m, {}, 1);
	check(!m.playing && m.shown.nodes.empty() && near(convert::matrices(s, m.shown)[0], formats::node::kIdentity), "motion: nothing to play");
	convert::play(all, m, stand);
	convert::step(all, s, m, {}, 0.5f);
	check(close(m.place, 0.25f) && close(height(m), 0) && m.playing == stand, "motion: the first is not faded");
	convert::step(all, s, m, {}, 1.75f);
	check(close(m.place, 0.125f) && !m.ended, "motion: repeats from the start");

	// Into a clip that repeats: the place is kept, and the fade is slow at both ends.
	convert::play(all, m, lie);
	convert::step(all, s, m, {}, 0.1f);
	check(close(m.place, 0.125f + 0.025f) && close(height(m), 12.5f), "motion: a quarter of a fade");
	convert::step(all, s, m, {}, 0.1f);
	check(close(height(m), 50), "motion: half of a fade");
	convert::step(all, s, m, {}, 0.1f);
	check(close(height(m), 87.5f), "motion: three quarters of a fade");
	convert::step(all, s, m, {}, 0.5f);
	check(close(height(m), 100), "motion: after a fade");

	// In the middle of a fade, from what is shown.
	convert::play(all, m, stand);
	convert::step(all, s, m, {}, 0.1f);
	check(close(height(m), 50), "motion: fading down");
	convert::play(all, m, lie);
	convert::step(all, s, m, {}, 0.2f);
	check(close(height(m), 75), "motion: from the middle of a fade");
	convert::step(all, s, m, {}, 1);

	// One that does not repeat: its first frame first, then to its last one, a bit faster than its length says.
	convert::play(all, m, once);
	convert::step(all, s, m, {}, 0.3f);
	check(m.place == 0 && !m.ended, "motion: the first frame");
	convert::step(all, s, m, {}, 0.4f);
	check(close(m.place, 0.4f * 1.25f) && !m.ended, "motion: faster");
	convert::step(all, s, m, {}, 0.2f);
	check(close(m.place, 0.75f) && !m.ended && close(height(m), 237.5f), "motion: near the end");
	convert::step(all, s, m, {}, 5);
	check(close(m.place, 0.8f) && m.ended && close(height(m), 240), "motion: the last frame, not back to the first");
	convert::step(all, s, m, {}, 5);
	check(close(m.place, 0.8f) && m.ended, "motion: stays there");
	convert::play(all, m, stand);
	check(!m.ended, "motion: no longer at an end");
	convert::step(all, s, m, {}, 0.2f);
	check(close(m.place, 0.1f), "motion: starts over after one that does not repeat");
	convert::play(all, m, backwards);
	convert::step(all, s, m, {}, 0.1f);
	check(close(m.place, 0.8f) && !m.ended, "motion: backwards from the last frame");
	convert::step(all, s, m, {}, 0.4f);
	check(close(m.place, 0.3f), "motion: backwards");
	convert::step(all, s, m, {}, 4);
	check(m.place == 0 && m.ended, "motion: backwards to the first");
	convert::play(all, m, shortest);
	convert::step(all, s, m, {}, 0);
	check(close(height(m), 500) && m.ended, "motion: one frame, and no fade");
	convert::step(all, s, m, {}, 0);
	check(m.place == 0, "motion: one frame and no time");
	convert::step(all, s, m, {}, 1);
	check(m.place == 0 && m.ended, "motion: one frame, later");

	// All of that at once: so long after it began, from a pose.
	const convert::LocalPose standing = m.shown;
	const auto later = [&](std::size_t which, float seconds) {
		convert::Motion out;
		out.shown = convert::after(all, s, standing, which, seconds);
		return height(out);
	};
	check(close(later(2, 0), 500) && close(later(2, 0.4f), 0.08f * 500 + 0.92f * 225) && close(later(2, 0.6f), 237.5f) && close(later(2, 5), 240), "motion: after a time");
	check(close(later(6, 1), 610) && close(later(6, 9), 610) && close(later(6, 400), 600), "motion: over and over");
	check(close(later(5, 0), 500) && close(later(5, 3), 500), "motion: one frame, after a time");

	// Into a blend: even, in the time given. What is aimed at is mixed, how fast it goes is how fast it is.
	convert::play(all, m, stand);
	convert::step(all, s, m, {}, 1);
	const float before = m.place;
	convert::play(all, m, walk, convert::kFadeBack);
	convert::step(all, s, m, {5, 15, 99}, 0.15f);
	check(close(m.place, before + 0.15f * (0.5f * 0.5f + 0.5f * 0.25f)) && close(height(m), 0.5f * 350), "motion: into a blend");
	// Far off: from what is shown, in the usual time, at every step.
	convert::step(all, s, m, {5, 15, 10}, 0.03f);
	check(close(height(m), 175 + 0.2f * 175), "motion: far off");
	convert::step(all, s, m, {5, 15, 10}, 0.03f);
	check(close(height(m), 210 + 0.2f * 140), "motion: far off again");
	convert::step(all, s, m, {14, 15, 9.9f}, 0.03f);
	check(close(height(m), 210 + 0.4f * 140), "motion: near");
	convert::step(all, s, m, {15, 15, 0}, 1);
	check(close(height(m), 350), "motion: the mix");
	const float there = m.place;
	convert::step(all, s, m, {500, 40, 0}, 0.1f);
	check(close(m.place, there + 0.2f - std::floor(there + 0.2f)), "motion: no faster than the blend");
	convert::play(all, m, {true, 0, true});
	convert::step(all, s, m, {40, 40, 0}, 0.1f);
	check(close(m.place, there - std::floor(there)), "motion: a blend backwards keeps the place");
	// Far off means nothing to a clip.
	convert::play(all, m, stand);
	convert::step(all, s, m, {0, 0, 99}, 0.1f);
	convert::step(all, s, m, {0, 0, 99}, 0.1f);
	check(close(height(m), 0), "motion: a clip is not faded into again");

	// Turns are faded too, the short way, and a bone that only one moves is not.
	const float half = std::sqrt(0.5f);
	convert::LocalPose a, b;
	a.nodes = {{}, {}, {true, {0, 0, 0, 1}, {0, 0, 0}}, {true, {0, 0, 0, 1}, {}}, {}};
	b.nodes = {{}, {}, {true, {0, 0, -half, -half}, {0, 8, 0}}, {}, {true, {half, 0, 0, half}, {}}};
	const auto middle = convert::fade(a, b, 0.5f);
	check(close(middle.nodes[2].turn[2], std::sin(0.3926991f)) && close(middle.nodes[2].turn[3], std::cos(0.3926991f)) && close(middle.nodes[2].position[1], 4),
		  "fade: halfway");
	check(!middle.nodes[3].moved && middle.nodes[4].moved && middle.nodes[4].turn[0] == half, "fade: a bone that only one moves");
	const auto above = convert::over(a, b, 0.5f);
	check(close(above.nodes[2].turn[2], std::sin(0.3926991f)) && above.nodes[3].moved && above.nodes[4].moved, "over: only what the second moves");
	check(convert::over(a, {}, 1).nodes.size() == a.nodes.size() && convert::over({}, b, 1).nodes.empty() && convert::over(a, b, 0).nodes[2].position[1] == 0, "over: nothing");
	check(convert::fade({}, b, 0.5f).nodes[2].position[1] == 8 && convert::fade(a, {}, 0.5f).nodes.empty(), "fade: from and to nothing");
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
	// Bone records: the third node is bone 1 and the fourth bone 0, against the file's order; the first has a record
	// that is not a bone's, and the second none.
	put(out, node(0) + 0xD4, 0x618);
	put(out, 0x618, 0x100FF);
	put(out, node(2) + 0xD4, 0x620);
	put(out, 0x620, 0x20001);
	put(out, node(3) + 0xD4, 0x624);
	put(out, 0x624, 0x20000);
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
		check(!n[0].bone && !n[1].bone && n[2].bone == 1 && n[3].bone == 0, "bone numbers");
		// The palette goes by the numbers: bone 0 is the fourth node, which moves; bone 1, the third, does not.
		formats::Clip clip{7, 1, 1, 1, 0, 0, true, false, {}};
		clip.tracks = {{0x13, {{0, 0, 0}}, {{0, 0, std::sqrt(0.5f), std::sqrt(0.5f)}}}};
		const auto bones = convert::pose(**found, &clip, 0);
		check(bones.size() == 2 && !near(bones[0], formats::node::kIdentity) && near(bones[1], formats::node::kIdentity), "the palette by bone numbers");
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
	reject("bone record outside", [](Bytes &b) { put(b, kNodes + 2 * kStep + 0xD4, 0x63E); });
	reject("bone number over a byte", [](Bytes &b) { put(b, 0x620, 0x20100); });
	reject("two bones with one number", [](Bytes &b) { put(b, 0x620, 0x20000); });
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
		put(chain, at + 0xD4, 0);  // the copy is no bone, so that no number is had twice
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

// FTB1's records of way 3 are what the teammate does on an order: FTB2's way 2, for the teammate only (actions.md).
void testOrdered() {
	Bytes entry(0x14 + 8 + 2 * 116);
	put(entry, 0, 0x14);
	put(entry, 4, 0x1C);
	put(entry, 8, 0x1C);
	for (std::uint32_t i = 0; i < 2; ++i) {
		const std::size_t at = 0x1C + 116 * i;
		put(entry, 0x14 + 4 * i, static_cast<std::uint32_t>(at));
		put(entry, at + 8, 1 + i);
		put(entry, at + 0x20, 7 + i);
		put(entry, at + 0x24, 9);
		put(entry, at + 0x34, (i == 0 ? 3u : 2u) << 16 | 0xBEEF);
		putFloat(entry, at + 0x3C, 20);
		putFloat(entry, at + 0x40, -1);
		put(entry, at + 0x44, 0xFFFFFFFF);
	}
	const auto usables = formats::parseUsables(entry);
	check(usables && usables->size() == 2, "both read");
	check(usables && (*usables)[0].how == 2 && (*usables)[0].sides == 0x200000, "way 3: the teammate's, on an order");
	check(usables && (*usables)[1].how == 2 && (*usables)[1].sides == 0xFFFFFFFF, "way 2 as it is");
}

int main() {
	testNames();
	testOrdered();
	testParse();
	testSet();
	testSetHostile();
	testWeapon();
	testPose();
	testBlends();
	testMix();
	testMotion();
	testSkeleton();
	return failures == 0 ? 0 : 1;
}
