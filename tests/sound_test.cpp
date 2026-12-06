// Banks of sounds that are made here, and what the player makes of them.
#include <SDL3/SDL.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <random>

#include "audio/output.h"
#include "formats/names.h"
#include "formats/sound_list.h"

using namespace socom;
using Bytes = std::vector<std::byte>;
using formats::SoundBank;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put32(Bytes &out, std::uint32_t value) {
	for (unsigned i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

void put16(Bytes &out, unsigned value) {
	out.push_back(static_cast<std::byte>(value));
	out.push_back(static_cast<std::byte>(value >> 8));
}

struct Grain {
	std::uint8_t kind;
	std::uint32_t value = 0, wait = 0;
};
struct Tone {
	int volume = 127, pan = 0;
	std::uint32_t lines = 1;  // of samples, of a sound of its own
	bool loop = false;
	unsigned envelope1 = 0x00FF, envelope2 = 0x1FC0;  // at once, and at once off
	int note = -62, fine = 68;
	unsigned bend = 0;
};
struct Sound {
	std::string name;
	std::vector<Grain> grains;
	int volume = 127, pan = 0;
};

// A line of samples at a constant, as no filter and shift 0 make it.
void line(Bytes &out, unsigned flags, unsigned nibble) {
	out.push_back(std::byte{0});
	out.push_back(static_cast<std::byte>(flags));
	out.insert(out.end(), 14, static_cast<std::byte>(nibble * 17));
}

// Tones are the parts, one after the other, and then one child that plays a sound by its name.
Bytes bankOf(const std::vector<Sound> &sounds, const std::vector<Tone> &tones, const std::string &child = ".B", const std::array<std::uint32_t, 4> &oscillator = {}) {
	Bytes samples, parts, table, grains, names;
	for (const Tone &tone : tones) {
		const std::size_t at = samples.size();
		for (std::uint32_t i = 0; i < tone.lines; ++i) {
			const bool last = i + 1 == tone.lines;
			line(samples, tone.loop ? (last ? 3 : i == 0 ? 6 : 2) : (last ? 1 : 0), 4);
		}
		parts.push_back(std::byte{0});
		parts.push_back(static_cast<std::byte>(tone.volume));
		parts.push_back(static_cast<std::byte>(tone.note));
		parts.push_back(static_cast<std::byte>(tone.fine));
		put16(parts, static_cast<unsigned>(tone.pan) & 0xFFFF);
		put16(parts, 0);
		put16(parts, tone.bend * 257);
		put16(parts, tone.envelope1);
		put16(parts, tone.envelope2);
		put16(parts, 0);
		put32(parts, static_cast<std::uint32_t>(at));
		put32(parts, static_cast<std::uint32_t>(samples.size() - at));
	}
	put32(parts, 127);
	put32(parts, 0);
	put32(parts, 0);
	put32(parts, 0xFFFFFFFF);
	Bytes called(16);
	std::memcpy(called.data(), child.data(), std::min<std::size_t>(child.size(), 15));
	parts.insert(parts.end(), called.begin(), called.end());
	for (const std::uint32_t word : oscillator) {
		put32(parts, word);
	}
	std::size_t first = 0;
	for (std::size_t i = 0; i < sounds.size(); ++i) {
		const Sound &sound = sounds[i];
		table.push_back(static_cast<std::byte>(sound.volume));
		table.push_back(std::byte{0});
		put16(table, static_cast<unsigned>(sound.pan) & 0xFFFF);
		table.push_back(static_cast<std::byte>(sound.grains.size()));
		table.push_back(std::byte{0});
		put16(table, 0);
		put32(table, static_cast<std::uint32_t>(first * 8));
		first += sound.grains.size();
		for (const Grain &grain : sound.grains) {
			put32(grains, (std::uint32_t{grain.kind} << 24) | (grain.value & 0xFFFFFF));
			put32(grains, grain.wait);
		}
		Bytes name(16);
		std::memcpy(name.data(), sound.name.data(), std::min<std::size_t>(sound.name.size(), 16));
		names.insert(names.end(), name.begin(), name.end());
		put32(names, static_cast<std::uint32_t>(i));
	}
	Bytes block;
	for (const char c : {'S', 'B', 'l', 'k'}) {
		block.push_back(static_cast<std::byte>(c));
	}
	put32(block, 3);
	put32(block, 0x104);
	put32(block, 0);
	put16(block, 0);
	put16(block, 0);
	put16(block, 0);
	put16(block, static_cast<unsigned>(sounds.size()));
	put16(block, static_cast<unsigned>(first));
	put16(block, static_cast<unsigned>(tones.size()));
	const std::size_t grainsAt = 0x40 + table.size(), partsAt = grainsAt + grains.size(), namesAt = partsAt + parts.size();
	put32(block, 0x40);
	put32(block, static_cast<std::uint32_t>(grainsAt));
	put32(block, 0);
	put32(block, static_cast<std::uint32_t>(samples.size()));
	put32(block, static_cast<std::uint32_t>(samples.size()));
	put32(block, 0);
	put32(block, static_cast<std::uint32_t>(partsAt));
	put32(block, static_cast<std::uint32_t>(namesAt));
	put32(block, 0);
	for (const Bytes *piece : {&table, &grains, &parts}) {
		block.insert(block.end(), piece->begin(), piece->end());
	}
	block.insert(block.end(), 0x98, std::byte{0});
	block.insert(block.end(), names.begin(), names.end());
	Bytes out;
	put32(out, 3);
	put32(out, 2);
	put32(out, 0x18);
	put32(out, static_cast<std::uint32_t>(block.size()));
	put32(out, static_cast<std::uint32_t>(0x18 + block.size()));
	put32(out, static_cast<std::uint32_t>(samples.size()));
	out.insert(out.end(), block.begin(), block.end());
	out.insert(out.end(), samples.begin(), samples.end());
	return out;
}

std::shared_ptr<const SoundBank> parsed(const Bytes &bytes) {
	auto bank = formats::parseSoundBank(bytes);
	check(bank.has_value(), bank ? "" : "made bank: " + bank.error().message);
	return std::make_shared<const SoundBank>(bank ? std::move(*bank) : SoundBank{});
}

// Frames of the left side.
std::vector<float> heard(audio::Player &player, std::size_t frames, std::vector<float> *right = nullptr) {
	std::vector<float> both(2 * frames), left;
	player.mix(both);
	for (std::size_t i = 0; i < both.size(); i += 2) {
		left.push_back(both[i]);
		if (right != nullptr) {
			right->push_back(both[i + 1]);
		}
	}
	return left;
}

// Where something is heard first, or the end.
std::size_t startOf(const std::vector<float> &values) {
	return static_cast<std::size_t>(std::ranges::find_if(values, [](float v) { return std::abs(v) > 0.001F; }) - values.begin());
}

bool near(float a, float b, float by = 0.005F) { return std::abs(a - b) <= by; }

constexpr Tone kLong{.lines = 4000};
// What a line of these samples is at: 4 of 8.
constexpr float kLevel = 0.5F;
const float kHalf = std::sqrt(0.5F);

void testSamples() {
	Bytes lines;
	line(lines, 0, 4);
	line(lines, 1, 15);
	line(lines, 7, 4);
	const auto out = formats::decodeSound(lines);
	check(out && out->values.size() == 56 && !out->loop && out->values[0] == 16384 && out->values[55] == -4096, "two lines, and the one behind the end is not heard");
	lines.clear();
	line(lines, 2, 1);
	line(lines, 6, 1);
	line(lines, 3, 1);
	const auto loop = formats::decodeSound(lines);
	check(loop && loop->loop == 28, "a loop from its second line");
	// Filter 1 keeps 60 of 64 of the sample before.
	Bytes filtered;
	line(filtered, 1, 0);
	filtered[0] = std::byte{0x10};
	filtered[2] = std::byte{0x04};
	const auto fades = formats::decodeSound(filtered);
	check(fades && fades->values[0] == 16384 && fades->values[1] == 15360 && fades->values[2] == 14400, "a filter");
	for (const unsigned head : {0x50u, 0x0Du}) {
		Bytes wrong;
		line(wrong, 1, 0);
		wrong[0] = static_cast<std::byte>(head);
		check(!formats::decodeSound(wrong), "a line that cannot be");
	}
	Bytes endless;
	line(endless, 0, 0);
	check(!formats::decodeSound(endless) && !formats::decodeSound({}) && !formats::decodeSound(std::span(endless).first(8)), "no end");
}

void testParse() {
	const Bytes good = bankOf({{".A", {{1, 0}, {5, 24}}}, {".B", {{1, 0}}}}, {Tone{}});
	const auto bank = formats::parseSoundBank(good);
	check(bank && bank->sounds.size() == 2 && bank->find(".B") == &bank->sounds[1] && bank->find("B") == nullptr && bank->find("") == nullptr, "names");
	check(bank && bank->tones.size() == 1 && bank->samples.size() == 1 && bank->children.size() == 1 && bank->children[0].name == ".B", "shared parts");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseSoundBank(std::span(good).first(size)), "cut off at " + std::to_string(size));
	}
	check(!formats::parseSoundBank(bankOf({{".A", {{99, 0}}}}, {Tone{}})), "an unknown kind");
	check(!formats::parseSoundBank(bankOf({{".A", {{1, 0x900000}}}}, {Tone{}})), "a tone outside");
	check(!formats::parseSoundBank(bankOf({{".A", {{1, 0}}}}, {Tone{.note = 60}})), "a note above zero");
	check(!formats::parseSoundBank(bankOf({{".A", {{20, 0, 0x80000000}}}}, {Tone{}})), "a wait below zero");
	check(!formats::parseSoundBank(bankOf({{".A", {{1, 0}}, 200}}, {Tone{}})), "a volume too high");
	// Whatever is changed, it is refused or can be played.
	std::mt19937 random(7);
	for (int i = 0; i < 4000; ++i) {
		Bytes changed = good;
		for (int k = 0; k < 3; ++k) {
			changed[random() % changed.size()] = static_cast<std::byte>(random());
		}
		if (auto odd = formats::parseSoundBank(changed)) {
			audio::Player player;
			player.add(std::make_shared<const SoundBank>(std::move(*odd)));
			player.play(".A");
			player.play(".B");
			const auto out = heard(player, 600);
			check(std::ranges::all_of(out, [](float v) { return std::isfinite(v) && std::abs(v) <= 1; }), "finite");
		}
	}
}

// What is heard of one sound, some way in.
float level(const std::vector<Grain> &grains, const std::vector<Tone> &tones, int volume = 127, float by = 1, int pan = 0, float *right = nullptr) {
	audio::Player player;
	player.add(parsed(bankOf({{".A", grains, volume}}, tones)));
	check(player.play(".A", by, pan), "plays");
	std::vector<float> other;
	const auto left = heard(player, 2000, &other);
	if (right != nullptr) {
		*right = other[1500];
	}
	return left[1500];
}

void testVolume() {
	float right = 0;
	check(near(level({{1, 0}}, {kLong}, 127, 1, 0, &right), kLevel * kHalf) && near(right, kLevel * kHalf), "full");
	Tone tone = kLong;
	tone.volume = 110;
	// 78 and 95 of 127, docs/re/sound-banks.md.
	check(near(level({{1, 0}}, {tone}, 100), kLevel * kHalf * 78 * 95 / 127 / 127), "of sound and tone");
	check(near(level({{1, 0}}, {kLong}, 127, 0.5F), kLevel * kHalf / 2), "of who asks");
	const float left = level({{1, 0}}, {kLong}, 127, 1, 90, &right);
	check(near(left, 0) && near(right, kLevel), "to the right");
	tone = kLong;
	tone.pan = 60;
	check(near(level({{1, 0}}, {tone}, 127, 1, -60, &right), kLevel * kHalf), "pans add up");
	check(near(level({{1, 0}}, {kLong}, 127, 1, 180, &right), kLevel * kHalf) && near(right, kLevel * kHalf), "behind");
	check(near(level({{1, 0}}, {kLong}, 127, 1, 270, &right), kLevel) && near(right, 0), "to the left");
	tone = kLong;
	tone.volume = -2;
	check(near(level({{30, 100u << 8 | 1}, {1, 0}}, {tone}), kLevel * kHalf * 78 / 127), "of a register");
	tone.volume = 127;
	tone.pan = -1;
	check(near(level({{30, 32u << 8}, {1, 0}}, {tone}, 127, 1, 0, &right), 0) && near(right, kLevel), "pan of a register");
}

std::size_t lengthOf(const std::vector<Grain> &grains, const Tone &tone) {
	audio::Player player;
	player.add(parsed(bankOf({{".A", grains}}, {tone})));
	player.play(".A");
	const auto out = heard(player, 60'000);
	check(player.sounds() == 0, "ends");
	return static_cast<std::size_t>(std::ranges::count_if(out, [](float v) { return std::abs(v) > 0.001F; }));
}

void testPitch() {
	// 4000 samples at a pitch of 1 are as many, and an octave higher half.
	Tone tone{.lines = 200, .fine = 66};
	const auto near5600 = [](std::size_t got, std::size_t want) { return got + 15 >= want && got <= want + 15; };
	check(near5600(lengthOf({{1, 0}}, tone), 5600), "as it is");
	tone.note = -50;
	check(near5600(lengthOf({{1, 0}}, tone), 2800), "an octave higher");
	tone.note = -62;
	tone.bend = 12;
	check(near5600(lengthOf({{28, 127}, {1, 0}}, tone), 2800) && near5600(lengthOf({{28, 100}, {29, 27}, {1, 0}}, tone), 2800), "bent up");
	check(near5600(lengthOf({{28, 0xFFFF80}, {1, 0}}, tone), 11200), "bent down");
}

// An oscillator is after the tones and the child.
void testOscillator() {
	const auto word = [](std::uint32_t target, std::uint32_t shape, std::uint32_t depth, std::uint32_t start = 0, std::uint32_t step = 0, std::uint32_t which = 0) {
		return std::array<std::uint32_t, 4>{which | target << 8 | shape << 24, 0x400 | depth << 16, start << 16, step};
	};
	const auto heardWith = [&](const std::array<std::uint32_t, 4> &what, std::size_t at, float *right) {
		audio::Player player;
		player.add(parsed(bankOf({{".A", {{4, 56}, {1, 0}}}}, {kLong}, ".B", what)));
		player.play(".A");
		std::vector<float> other;
		const auto left = heard(player, at + 1, &other);
		*right = other[at];
		return left[at];
	};
	float right = 0;
	// Half of what there is: a quarter of a turn to the side.
	check(near(heardWith(word(2, 1, 512), 1500, &right), 0) && near(right, kLevel), "a sine begins at its most");
	check(near(heardWith(word(2, 3, 512), 1500, &right), kLevel * kHalf) && near(right, kLevel * kHalf), "a triangle in the middle");
	check(near(heardWith(word(2, 3, 512, 512), 1500, &right), 0), "unless it starts later");
	check(near(heardWith(word(2, 4, 512, 1536), 1500, &right), kLevel * std::cos(std::numbers::pi_v<float> / 8), 0.01F), "a saw jumps in the middle");
	check(near(heardWith(word(1, 1, 1024), 1500, &right), kLevel * kHalf), "volume begins as it is");
	check(near(heardWith(word(1, 1, 512, 1024), 1500, &right), kLevel * kHalf * 31 / 127, 0.01F), "and is half of it at the other end");
	// One turn in 256 ticks, 43,690 samples: after a quarter a sine is in the middle.
	check(near(heardWith(word(2, 1, 512, 0, 0x80000), 43'690 / 4, &right), kLevel * kHalf, 0.03F), "it goes on with the ticks");
	const auto length = [&](const std::array<std::uint32_t, 4> &what, unsigned bend) {
		audio::Player player;
		player.add(parsed(bankOf({{".A", {{4, 56}, {1, 0}}}}, {Tone{.lines = 200, .fine = 66, .bend = bend}}, ".B", what)));
		player.play(".A");
		const auto out = heard(player, 60'000);
		return static_cast<std::size_t>(std::ranges::count_if(out, [](float v) { return std::abs(v) > 0.001F; }));
	};
	const std::size_t higher = length(word(4, 1, 1024), 12), octave = length(word(3, 1, 256), 0), other = length(word(5, 1, 256), 0), square = length(word(3, 2, 256), 0);
	check(higher + 15 >= 2800 && higher <= 2815, "a whole bend: " + std::to_string(higher));
	check(octave + 15 >= 2800 && octave <= 2815, "an octave: " + std::to_string(octave));
	check(other > 5500 && square > 5500 && length(word(3, 1, 256, 0, 0, 9), 0) > 5500, "what is not known changes nothing");
}

// When tones of sounds of their own loudness start, as the volumes they add.
void testGrains() {
	const auto with = [](std::vector<Grain> grains) {
		audio::Player player;
		std::vector<Tone> tones{Tone{.volume = 127, .lines = 40}, Tone{.volume = 90, .lines = 40}};
		player.add(parsed(bankOf({{".A", std::move(grains)}, {".B", {{1, 24}}}}, tones)));
		player.play(".A");
		const auto out = heard(player, 30'000);
		std::string what;
		float before = 0;
		for (std::size_t i = 200; i < out.size(); i += 100) {
			const float now = out[i];
			const char kind = now > 0.3F ? 'a' : now > 0.1F ? 'b' : '-';
			const char last = before > 0.3F ? 'a' : before > 0.1F ? 'b' : '-';
			if (kind != last && kind != '-') {
				what += kind;
			}
			before = now;
		}
		return what;
	};
	check(with({{1, 0}, {38, 0}, {1, 24}}) == "ab", "waits for a tone");
	check(with({{1, 0}, {1, 24, 60}}) == "ab", "one later");
	check(with({{36, 1}, {1, 0}, {35, 1}, {1, 24}}) == "b", "goes to a marker");
	check(with({{1, 0}, {24, 0, 30}, {1, 24}}) == "a", "stops");
	check(with({{21, 0}, {39, 0x102}, {1, 0}, {1, 24}, {22, 0, 40}}).starts_with("abab"), "a cycle");
	for (const auto &[how, value, runs] : {std::tuple{0u, 2u, false}, {0u, 3u, false}, {0u, 4u, true}, {1u, 2u, false}, {1u, 3u, true}, {1u, 4u, false}, {2u, 2u, true}, {2u, 3u, false}, {2u, 4u, false}, {3u, 2u, true}}) {
		check(with({{30, 3u << 8 | 5}, {34, value << 16 | how << 8 | 5}, {1, 0}, {1, 24, 60}}) == (runs ? "ab" : "b"), "a test");
	}
	check(with({{30, 5}, {21, 0}, {1, 0}, {32, 5}, {34, 0x020105}, {24, 0}, {22, 0, 40}}) == "a", "a register counts");
	check(with({{31, 0x060605}, {34, 0x060105}, {1, 0}}) == "a" && with({{33, 5}, {34, 0x000005}, {1, 0}}) == "a", "chance between the same, and one less");
	check(with({{5, 48}}) == "b", "another sound, by its name");
	check(with({{30, 50u << 8 | 5}, {40, 5u << 8 | 10}, {34, 60u << 16 | 1u << 8 | 5}, {1, 0}}) == "a" && with({{30, 7u << 8 | 5}, {44, 6u << 8 | 5}, {34, 7u << 16 | 1u << 8 | 6}, {1, 0}}) == "a", "adds and copies");
	std::string seen;
	for (std::uint32_t seed = 1; seed < 12; ++seed) {
		audio::Player player(seed);
		player.add(parsed(bankOf({{".A", {{25, 0x102}, {1, 0}, {1, 24}}}}, {Tone{.volume = 127, .lines = 40}, Tone{.volume = 90, .lines = 40}})));
		player.play(".A");
		seen += heard(player, 1000)[900] > 0.3F ? 'a' : 'b';
	}
	check(seen.contains('a') && seen.contains('b'), "one by chance: " + seen);
}

void testTime() {
	audio::Player player;
	player.add(parsed(bankOf({{".A", {{20, 0, 240}, {1, 0}}}}, {kLong})));
	player.play(".A");
	const auto out = heard(player, 50'000);
	const std::size_t start = startOf(out);
	check(start >= 240 * 512 / 3 - 200 && start <= 240 * 512 / 3 + 300, "240 ticks: " + std::to_string(start));
	// The same in pieces of any size.
	audio::Player again;
	again.add(parsed(bankOf({{".A", {{20, 0, 240}, {1, 0}}}}, {kLong})));
	again.play(".A");
	std::vector<float> all;
	for (std::size_t size = 1; all.size() < 50'000; size = size * 7 % 611 + 1) {
		const auto piece = heard(again, size);
		all.insert(all.end(), piece.begin(), piece.end());
	}
	check(std::equal(out.begin(), out.end(), all.begin()), "pieces");
}

void testEnvelope() {
	audio::Envelope slow(0x3FFF, 0x1FC0);
	for (int i = 0; i < 100; ++i) {
		slow.step();
	}
	check(slow.level() > 0 && slow.level() < 3000, "rises slowly");
	audio::Envelope quick(0x00FF, 0x1FC0);
	for (int i = 0; i < 5; ++i) {
		quick.step();
	}
	check(quick.level() == 32767, "rises at once");
	quick.step();
	for (int i = 0; i < 100'000; ++i) {
		quick.step();
	}
	check(quick.level() == 32767 && !quick.done(), "stays");
	quick.release();
	for (int i = 0; i < 5; ++i) {
		quick.step();
	}
	check(quick.done(), "gone at once");
	audio::Envelope falls(0x0070, 0x1FC0);  // to a sixteenth
	for (int i = 0; i < 20'000; ++i) {
		falls.step();
	}
	check(falls.level() <= 0x800 && falls.level() > 0x700, "falls to its sustain level: " + std::to_string(falls.level()));
	audio::Envelope never(0x7FFF, 0xDFDF);
	for (int i = 0; i < 1000; ++i) {
		never.step();
	}
	check(never.level() == 0, "never rises");
}

void testLimits() {
	audio::Player player;
	// A loop without a wait, and sounds that play each other.
	player.add(parsed(bankOf({{".A", {{21, 0}, {22, 0}}}, {".B", {{5, 24}, {5, 24}, {5, 24}}}}, {Tone{}})));
	check(!player.play(".X") && player.undone().size() == 1 && player.undone().contains("sound .X"), "no such sound");
	player.play(".A");
	player.play(".B");
	heard(player, 3000);
	check(player.sounds() <= 64, "sounds that play themselves end");
	for (int i = 0; i < 200; ++i) {
		player.play(".A");
	}
	heard(player, 100);
	check(player.sounds() <= 64, "no more than so many");
	player.stop();
	check(player.sounds() == 0 && startOf(heard(player, 500)) == 500, "quiet");
	audio::Player voices;
	std::vector<Grain> many(200, Grain{1, 0});
	voices.add(parsed(bankOf({{".A", many}}, {Tone{.lines = 100, .loop = true}})));
	voices.play(".A");
	heard(voices, 1000);
	check(voices.tones() == 64, "nor tones");
}

class MemorySource final : public formats::Source {
public:
	explicit MemorySource(Bytes data) : data_(std::move(data)) {}
	std::uint64_t size() const override { return data_.size(); }
	std::expected<void, formats::Error> read(std::uint64_t offset, std::span<std::byte> out) override {
		if (offset > data_.size() || out.size() > data_.size() - offset) {
			return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, "outside"});
		}
		std::copy_n(data_.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
		return {};
	}

private:
	Bytes data_;
};

void chunk(Bytes &out, const char *name, const Bytes &body) {
	for (int i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::byte>(name[i]));
	}
	put32(out, static_cast<std::uint32_t>(body.size()));
	out.insert(out.end(), body.begin(), body.end());
}

// A stream of frames, each of which is its own number all through.
Bytes streamOf(std::uint32_t frames, std::uint32_t channels, std::uint32_t frameSize, std::optional<std::pair<std::uint32_t, std::uint32_t>> loop = {}, std::uint32_t skipped = 0) {
	Bytes format, fact, sampler, data, body, out;
	put32(format, channels << 16 | 0xFFFE);
	put32(format, 44'100);
	put32(format, 8000);
	put32(format, frameSize);
	put32(format, 0x08000022);
	put32(format, 3);
	for (const std::uint32_t word : {0xE923AABFu, 0x4471CB58u, 0xFAFF19A1u, 0x62CEE401u, 0x2E280001u, 0u, 0u}) {
		put32(format, word);
	}
	put32(fact, frames * 2048);
	put32(fact, skipped);
	if (loop) {
		for (const std::uint32_t word : {0u, 0u, 22676u, 60u, 0u, 0u, 0u, 1u, 24u, 0u, 0u, loop->first, loop->second, 0u, 0u}) {
			put32(sampler, word);
		}
	}
	for (std::uint32_t i = 0; i < frames; ++i) {
		data.insert(data.end(), frameSize, static_cast<std::byte>(i));
	}
	for (const char c : {'W', 'A', 'V', 'E'}) {
		body.push_back(static_cast<std::byte>(c));
	}
	chunk(body, "fmt ", format);
	chunk(body, "fact", fact);
	if (loop) {
		chunk(body, "smpl", sampler);
	}
	chunk(body, "data", data);
	chunk(out, "RIFF", body);
	return out;
}

void testStreamFile() {
	const Bytes good = streamOf(5, 2, 376, std::pair{2048u, 8191u}, 2048);
	MemorySource source(good);
	const auto stream = formats::parseSoundStream(source, 0, good.size());
	check(stream && stream->channels == 2 && stream->frameSize == 376 && stream->frames == 5 && stream->skipped == 2048 && stream->dataAt == good.size() - 5 * 376, "a stream");
	check(stream && stream->loop && stream->loop->begin == 1 && stream->loop->end == 4, "its loop, in frames");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseSoundStream(source, 0, size), "cut off");
	}
	check(!formats::parseSoundStream(source, 1, good.size()), "outside its source");
	MemorySource none(streamOf(0, 2, 376)), three(streamOf(2, 3, 376)), large(streamOf(1, 1, 9000));
	check(!formats::parseSoundStream(none, 0, none.size()) && !formats::parseSoundStream(three, 0, three.size()) && !formats::parseSoundStream(large, 0, large.size()), "refused");
	std::mt19937 random(5);
	for (int i = 0; i < 4000; ++i) {
		Bytes changed = good;
		for (int k = 0; k < 2; ++k) {
			changed[random() % 190] = static_cast<std::byte>(random());
		}
		MemorySource odd(changed);
		if (const auto out = formats::parseSoundStream(odd, 0, odd.size())) {
			check(out->frames > 0 && out->dataAt + out->frames * out->frameSize <= odd.size() && (!out->loop || out->loop->end <= out->frames), "inside");
		}
	}
}

// Makes a frame's number, over 100, of it.
class Numbers final : public audio::StreamDecoder {
public:
	std::expected<void, formats::Error> decode(std::span<const std::byte> frame, std::vector<float> &out) override {
		if (frame[0] == std::byte{9}) {
			return std::unexpected(formats::Error{formats::ErrorCode::Corrupt, "nine"});
		}
		out.resize(2 * formats::SoundStream::kFrameSamples, static_cast<float>(std::to_integer<int>(frame[0])) / 100);
		return {};
	}
};

void testStreams() {
	const auto playing = [](audio::Streams &streams, MemorySource &source, float volume = 1) {
		const auto stream = formats::parseSoundStream(source, 0, source.size());
		streams.setVolume(1, volume);
		check(stream && streams.play(source, *stream, 1, std::make_unique<Numbers>()), "plays");
	};
	const auto frames = [](audio::Streams &streams, std::size_t count) {
		std::vector<int> out;
		for (std::size_t i = 0; i < count; ++i) {
			std::vector<float> buffer(2 * 2048);
			streams.mix(buffer);
			out.push_back(static_cast<int>(std::lround(buffer[2000] * 100)));
		}
		return out;
	};
	MemorySource plain(streamOf(4, 1, 100)), loops(streamOf(6, 2, 100, std::pair{2 * 2048u, 5 * 2048u - 1})), late(streamOf(5, 1, 100, {}, 2048)), broken(streamOf(12, 1, 100));
	audio::Streams streams;
	playing(streams, plain);
	check(frames(streams, 5) == std::vector{0, 1, 2, 3, 0} && streams.playing() == 0, "to its end");
	playing(streams, loops);
	check(frames(streams, 10) == std::vector{0, 1, 2, 3, 4, 2, 3, 4, 2, 3} && streams.playing() == 1, "its loop, again and again");
	streams.stop();
	playing(streams, late);
	check(frames(streams, 4) == std::vector{1, 2, 3, 4}, "without its start");
	streams.stop();
	playing(streams, broken, 0.5F);
	check(frames(streams, 11) == std::vector{0, 1, 1, 2, 2, 3, 3, 4, 4, 0, 5} && streams.problems() == 1, "a frame that is broken is silent");
	streams.stop();
	const auto quarter = formats::parseSoundStream(plain, 0, plain.size());
	check(quarter && streams.play(plain, *quarter, 0, std::make_unique<Numbers>(), 5, 2).has_value() && streams.playing(5), "with a tag");
	check(frames(streams, 4) == std::vector{0, 2, 4, 6}, "and a part of its volume");
	check(quarter && streams.play(plain, *quarter, 0, std::make_unique<Numbers>(), 5).has_value() && streams.play(loops, *quarter, 0, std::make_unique<Numbers>(), 6).has_value(), "two");
	streams.stop(5);
	check(!streams.playing(5) && streams.playing(6), "one is stopped, the other goes on");
	streams.stop();
	playing(streams, loops);
	playing(streams, loops);
	check(streams.playing() == 1, "one that plays goes on");
	MemorySource other(streamOf(6, 2, 100, std::pair{2 * 2048u, 5 * 2048u - 1}));
	playing(streams, other);
	check(frames(streams, 3)[2] == 4, "over each other");
	check(streams.playing(0u) && !streams.playing(7u), "by their tags");
	streams.fade(4096);
	const auto fading = frames(streams, 3);
	check(fading[0] < 6 && fading[0] > 0 && fading[2] == 0 && streams.playing() == 0, "fades");
	std::vector<std::unique_ptr<MemorySource>> many;
	for (int i = 0; i < 20; ++i) {
		many.push_back(std::make_unique<MemorySource>(streamOf(6, 2, 100)));
		const auto stream = formats::parseSoundStream(*many.back(), 0, many.back()->size());
		const auto done = streams.play(*many.back(), *stream, 0, std::make_unique<Numbers>());
		check(done.has_value() == (i < 8), "no more than so many");
	}
}

// Whatever the bytes are, the decoder that is built in is an error or makes sound.
void testDecoder() {
	MemorySource source(streamOf(3, 2, 376));
	const auto stream = formats::parseSoundStream(source, 0, source.size());
	if (!stream) {
		check(false, "a stream");
		return;
	}
	auto decoder = audio::StreamDecoder::create(*stream);
	check(decoder.has_value() == (SOCOM_LIBAVCODEC != 0), "there is one if it is built in");
	if (!decoder) {
		audio::Streams streams;
		check(!streams.play(source, *stream, 0) && streams.playing() == 0, "nothing plays without one");
		return;
	}
	std::mt19937 random(3);
	for (int i = 0; i < 300; ++i) {
		std::vector<std::byte> frame(376);
		std::ranges::generate(frame, [&] { return static_cast<std::byte>(random()); });
		std::vector<float> out;
		if ((*decoder)->decode(frame, out)) {
			check(out.size() <= 2 * formats::SoundStream::kFrameSamples, "no more than a frame");
		}
	}
	std::vector<float> out;
	check(!(*decoder)->decode(std::vector<std::byte>(100), out), "a frame of another size");
}

Bytes listOf() {
	Bytes out(0x60);
	const auto word = [&](std::size_t at, std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	out.resize(0x60 + 40 + 16 + 3 * 32 + 64);
	word(0x00, 4);
	word(0x60, 50u << 16);
	word(0x64, 350);
	word(0x44, 0x60);
	word(0x48, 2);
	word(0x4C, 0x88);
	out[0x60 + 9] = std::byte{0x20};
	out[0x74 + 9] = std::byte{0x32};
	out[0x74 + 7] = std::byte{6};
	const std::array<std::array<std::uint32_t, 5>, 4> rows{{{0x912A28, 1, 0, 0, 0x60}, {0x913148, 2, 77, 0, 0x60}, {0x913148, 3, 78, 79, 0x74}, {0x913840, 4, 0, 0, 0x74}}};
	for (std::size_t i = 0; i < rows.size(); ++i) {
		const std::size_t at = 0x98 + 32 * i;
		word(0x88 + 4 * i, static_cast<std::uint32_t>(at));
		for (std::size_t k = 0; k < 5; ++k) {
			word(at + 4 * k, rows[i][k]);
		}
	}
	const std::size_t choice = 0x98 + 96;
	word(choice + 0x24, static_cast<std::uint32_t>(choice + 0x38));
	word(choice + 0x28, static_cast<std::uint32_t>(choice + 0x40));
	word(choice + 0x38, 0x98);
	word(choice + 0x3C, 0xB8);
	out.resize(choice + 0x44);
	return out;
}

void testList() {
	using Kind = formats::ListedSound::Kind;
	using Part = formats::ListedSound::Part;
	const Bytes good = listOf();
	const auto list = formats::parseSoundList(good);
	check(list && list->size() == 4 && list->at(1).kind == Kind::Bank && list->at(2).kind == Kind::Stream && list->at(2).file == 77 && list->at(2).part == Part::Music && list->at(1).near == 50 && list->at(1).far == 350 &&
			  list->at(3).part == Part::Speech && list->at(3).text == 79 && list->at(3).shown == 6 && list->at(2).text == 0 && list->at(4).kind == Kind::Choice && list->at(4).choices == std::vector<std::uint32_t>{1, 2},
		  "a list of sounds" + (list ? std::string() : ": " + list.error().message));
	Bytes scene = good;
	scene[0x60 + 9] = std::byte{0x60};
	const auto scenes = formats::parseSoundList(scene);
	check(scenes && scenes->at(2).part == Part::Effects, "a scene's");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseSoundList(std::span(good).first(size)), "cut off at " + std::to_string(size));
	}
	const auto word = [](Bytes &out, std::size_t at, std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	constexpr std::size_t kLast = 0x98 + 96;
	Bytes three = good;
	word(three, kLast, 0x9135F0);
	const auto voices = formats::parseSoundList(three);
	check(voices && voices->at(4).kind == Kind::Choice && voices->at(4).choices.size() == 2, "of three voices");
	Bytes timed = good;
	timed.resize(kLast + 0x4C);
	word(timed, kLast, 0x9133D8);
	word(timed, kLast + 0x34, 0);
	word(timed, kLast + 0x38, std::bit_cast<std::uint32_t>(16.0F));
	word(timed, kLast + 0x3C, 1);
	word(timed, kLast + 0x40, 0xB8);
	const auto sequence = formats::parseSoundList(timed);
	check(sequence && sequence->at(4).kind == Kind::Sequence && sequence->at(4).steps == std::vector<formats::ListedSound::Step>{{0, 16}, {2, 0}}, "a sequence");
	for (std::size_t size = kLast; size < timed.size(); ++size) {
		check(!formats::parseSoundList(std::span(timed).first(size)), "a sequence that is cut off");
	}
	for (const float wait : {-1.0F, 1e9F, std::numeric_limits<float>::quiet_NaN()}) {
		word(timed, kLast + 0x38, std::bit_cast<std::uint32_t>(wait));
		check(!formats::parseSoundList(timed), "no time");
	}
	Bytes music(0x10 + 12 + 3 * 12);
	word(music, 8, 0x10);
	word(music, 0x10, 2);
	word(music, 0x14, 1);
	for (std::uint32_t i = 0; i < 3; ++i) {
		word(music, 0x1C + 12 * i, 70 + i);
	}
	const auto parsedMusic = formats::parseMusic(music);
	check(parsedMusic && *parsedMusic == formats::Music{{70, 71}, {72}}, "a mission's music");
	for (std::size_t size = 0; size < music.size(); ++size) {
		check(!formats::parseMusic(std::span(music).first(size)), "music that is cut off");
	}
	word(music, 0x10, 0xFFFFFFFF);
	check(!formats::parseMusic(music), "too much of it");
	// The ambient palette: a word, then records of 24 bytes.
	Bytes palette(4 + 3 * 24 + 8);
	word(palette, 4, 0);
	word(palette, 4 + 24, 801);
	word(palette, 4 + 48, 802);
	const auto parsedPalette = formats::parseAmbience(palette);
	check(parsedPalette && *parsedPalette == std::vector<std::uint32_t>{0, 801, 802}, "the ambient palette, whole records only");
	check(!formats::parseAmbience(std::span(palette).first(27)) && formats::parseAmbience(std::span(palette).first(28)), "too short for one record");
	Bytes big(4 + 40 * 24);
	check(formats::parseAmbience(big)->size() == 32, "as many as five bits can name");
	std::mt19937 random(9);
	for (int i = 0; i < 4000; ++i) {
		Bytes changed = good;
		changed[random() % changed.size()] = static_cast<std::byte>(random());
		(void)formats::parseSoundList(changed);
	}
}

// Fireteam Bravo 1's list: offsets at 44, each sound with its settings in it (docs/re/sound-list.md).
void testInlineList() {
	using Kind = formats::ListedSound::Kind;
	using Part = formats::ListedSound::Part;
	const auto word = [](Bytes &out, std::size_t at, std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	constexpr std::size_t kFirst = 0x44 + 5 * 4, kChoice = kFirst + 3 * 48, kSequence = kChoice + 96;
	Bytes good(kSequence + 0x58);
	word(good, 0, 5);
	const std::array<std::pair<std::uint32_t, std::size_t>, 5> sounds{{{0x85BDE8, kFirst}, {0x85C4B0, kFirst + 48}, {0x85C408, kFirst + 96}, {0x85C8D0, kChoice}, {0x85C748, kSequence}}};
	for (std::size_t i = 0; i < sounds.size(); ++i) {
		const auto [kind, at] = sounds[i];
		word(good, 0x44 + 4 * i, static_cast<std::uint32_t>(at));
		word(good, at, kind);
		word(good, at + 0x0C, static_cast<std::uint32_t>(i + 1));
	}
	word(good, kFirst + 4, 50u << 16);
	word(good, kFirst + 8, 350);
	word(good, kFirst + 48 + 0x14, 77);
	good[kFirst + 48 + 0x11] = std::byte{0x20};
	word(good, kFirst + 96 + 0x14, 78);
	word(good, kFirst + 96 + 0x18, 79);
	good[kFirst + 96 + 0x0B] = std::byte{6};
	good[kFirst + 96 + 0x11] = std::byte{0x32};
	word(good, kChoice + 0x30, static_cast<std::uint32_t>(kChoice + 0x50));
	word(good, kChoice + 0x34, static_cast<std::uint32_t>(kChoice + 0x58));
	word(good, kChoice + 0x50, static_cast<std::uint32_t>(kFirst));
	word(good, kChoice + 0x54, static_cast<std::uint32_t>(kFirst + 48));
	word(good, kSequence + 0x44, std::bit_cast<std::uint32_t>(16.0F));
	word(good, kSequence + 0x4C, static_cast<std::uint32_t>(kFirst + 96));
	const auto list = formats::parseSoundListInline(good);
	check(list && list->size() == 5 && list->at(1).kind == Kind::Bank && list->at(1).near == 50 && list->at(1).far == 350 && list->at(2).kind == Kind::Stream &&
			  list->at(2).file == 77 && list->at(2).part == Part::Music && list->at(2).text == 0 && list->at(3).file == 78 && list->at(3).text == 79 &&
			  list->at(3).shown == 6 && list->at(3).part == Part::Speech && list->at(4).kind == Kind::Choice && list->at(4).choices == std::vector<std::uint32_t>{1, 2} &&
			  list->at(5).kind == Kind::Sequence && list->at(5).steps == std::vector<formats::ListedSound::Step>{{0, 16}, {3, 0}},
		  "Fireteam Bravo 1's list of sounds" + (list ? std::string() : ": " + list.error().message));
	Bytes other = good;
	word(other, kFirst, 0x912A28);
	check(formats::SoundListInline{}.list(good) && !formats::SoundListTable{}.list(good) && !formats::parseSoundListInline(other), "each game's list is read by its own reader only");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseSoundListInline(std::span(good).first(size)), "Fireteam Bravo 1's list cut off at " + std::to_string(size));
	}
	Bytes far = good;
	word(far, kChoice + 0x34, 0xFFFFFFF0);
	check(!formats::parseSoundListInline(far), "choices outside");
	far = good;
	word(far, kSequence + 0x44, std::bit_cast<std::uint32_t>(-1.0F));
	check(!formats::parseSoundListInline(far), "a step of no time");
	std::mt19937 random(11);
	for (int i = 0; i < 4000; ++i) {
		Bytes changed = good;
		changed[random() % changed.size()] = static_cast<std::byte>(random());
		(void)formats::parseSoundListInline(changed);
	}
}

// What a mission says of its sounds.
void testMissionLists() {
	const auto word = [](Bytes &out, std::size_t at, std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	Bytes longer(0x18 + 28);
	word(longer, 0, 0x14);
	word(longer, 0x14, 1);
	std::memcpy(longer.data() + 0x18, "A_P331", 6);
	const auto older = formats::parseBankNames(longer);
	check(older && *older == std::vector<std::string>{"A_P331"}, "names of banks after a longer header, as Fireteam Bravo 1's");
	word(longer, 0, 2);
	check(!formats::parseBankNames(longer), "a number of banks inside the first word");
	Bytes banks(0x14 + 2 * 28);
	word(banks, 0, 0x10);
	word(banks, 0x10, 2);
	std::memcpy(banks.data() + 0x14, "FX_A2", 5);
	std::memcpy(banks.data() + 0x30, "HUD", 3);
	const auto names = formats::parseBankNames(banks);
	check(names && *names == std::vector<std::string>{"FX_A2", "HUD"}, "names of banks");
	for (std::size_t size = 0; size < banks.size(); ++size) {
		check(!formats::parseBankNames(std::span(banks).first(size)), "cut off");
	}
	banks[0x15] = std::byte{'/'};
	check(!formats::parseBankNames(banks), "a name that could be a path");
	word(banks, 0x10, 0xFFFFFFFF);
	check(!formats::parseBankNames(banks), "too many");

	Bytes floors(0x28 + 2 * 4 + 2 * 92);
	word(floors, 0x1C, 0x30);
	for (std::uint32_t i = 0; i < 2; ++i) {
		word(floors, 0x28 + 4 * i, 0x30 + 92 * i);
		for (std::uint32_t k = 0; k < 6; ++k) {
			word(floors, 0x30 + 92 * i + 4 * k, 100 * i + k);
		}
	}
	const auto steps = formats::parseStepSounds(floors);
	check(steps && steps->size() == 2 && (*steps)[1].run == 101 && (*steps)[1].sneak == 102 && (*steps)[1].crawl == 103 && (*steps)[1].land == 104, "steps; landing is the jumping one");
	for (std::size_t size = 0; size < floors.size(); ++size) {
		check(!formats::parseStepSounds(std::span(floors).first(size)), "cut off");
	}

	Bytes arms(0x300);
	word(arms, 0x64, 0x80);
	word(arms, 0x68, 0x84);
	word(arms, 0x80, 0x90);
	word(arms, 0x90 + 0x190, 7);
	word(arms, 0x90 + 0x19C, 0x2C0);
	word(arms, 0x2C0 + 0x3C, 9);
	const auto reloads = formats::parseReloadSounds(arms);
	check(reloads && reloads->size() == 1 && reloads->at(7) == 9, "reloading");
	for (std::size_t size = 0; size < 0x300; ++size) {
		(void)formats::parseReloadSounds(std::span(arms).first(size));
	}
	check(!formats::parseReloadSounds(std::span(arms).first(0x2C0)), "cut off");
}

// Which sound of a bank is which, and what people say.
void testPlaces() {
	const auto word = [](Bytes &out, std::size_t at, std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	Bytes list(0x60 + 0x70);
	word(list, 8, 0x60);
	word(list, 0x60, 0x70);  // one bank
	word(list, 0x64, 0x74);
	word(list, 0x70, 0x78);
	word(list, 0x78, 0x90);  // of two sounds
	word(list, 0x7C, 0x98);
	word(list, 0x88, 77);
	word(list, 0x90, 0xA0);
	word(list, 0x94, 0xB0);
	word(list, 0xA0, 11);
	word(list, 0xAC, 4);
	word(list, 0xB0, 12);
	word(list, 0xBC, 2);
	const auto banks = formats::parseBankSounds(list);
	check(banks && banks->size() == 1 && banks->at(77) == std::map<std::uint32_t, std::uint32_t>{{4, 11}, {2, 12}}, "places of sounds");
	for (std::size_t size = 0; size < 0xC0; ++size) {
		check(!formats::parseBankSounds(std::span(list).first(size)), "cut off at " + std::to_string(size));
	}
	std::mt19937 random(4);
	for (int i = 0; i < 4000; ++i) {
		Bytes changed = list;
		changed[random() % changed.size()] = static_cast<std::byte>(random());
		(void)formats::parseBankSounds(changed);
	}

	Bytes people(0x40 + 0x4D4);
	word(people, 0x24, 0x30);
	word(people, 0x28, 0x34);
	word(people, 0x30, 0x40);
	word(people, 0x40, 5);
	word(people, 0x40 + 0xCC, 99);
	const auto voices = formats::parseVoices(people);
	check(voices && voices->size() == 1 && voices->at(5).death() == 99, "what they say");
	for (std::size_t size = 0; size < people.size(); ++size) {
		check(!formats::parseVoices(std::span(people).first(size)), "cut off");
	}
	// A bank without names takes them from there.
	auto bank = formats::parseSoundBank(bankOf({{"", {{1, 0}}}}, {kLong}));
	check(bank && bank->sounds[0].hash == 0, "no name");
	if (bank) {
		bank->sounds[0].hash = 11;
		audio::Player player;
		player.add(std::make_shared<const SoundBank>(std::move(*bank)));
		check(player.play(11) && !player.play(0u), "by the hash it was given");
	}
}

// Those that are placed, or ended, later.
void testPlaced() {
	audio::Player player;
	player.add(parsed(bankOf({{".A", {{1, 0}}}, {".B", {{1, 0}}}}, {Tone{.lines = 40, .loop = true}})));
	const auto name = [](std::string_view text) { return formats::nameHash(text); };
	check(player.play(name(".A"), 1, 0, 5) && player.play(name(".B"), 1, 0, 6) && !player.play(name(".C"), 1, 0, 7), "by its hash");
	std::vector<float> right;
	heard(player, 2000);
	check(player.playing(5) && player.playing(6) && !player.playing(7) && !player.playing(0), "they go on");
	player.stop(6);
	player.place(5, 0.5F, 90);
	const auto left = heard(player, 500, &right);
	check(near(left[400], 0) && near(right[400], kLevel / 2) && !player.playing(6), "to the right, half as loud, alone");
	// What it plays is turned with it.
	audio::Player both;
	both.add(parsed(bankOf({{".A", {{5, 24}}}, {".B", {{1, 0}}}}, {Tone{.lines = 40, .loop = true}})));
	both.play(name(".A"), 1, 0, 3);
	heard(both, 2000);
	both.place(3, 1, -90);
	right.clear();
	check(near(heard(both, 500, &right)[400], kLevel) && near(right[400], 0), "another sound too");
	both.stop(3);
	check(both.sounds() == 0, "both end");
}

// Without a device of the system's.
void testOutput() {
	SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
	{
		auto output = audio::Output::create();
		if (!output) {
			check(false, "a device: " + output.error());
			return;
		}
		audio::Streams streams;
		audio::Player player;
		player.add(parsed(bankOf({{".A", {{1, 0}}}}, {Tone{.lines = 2}})));
		player.play(".A");
		for (int i = 0; i < 50 && player.sounds() > 0; ++i) {
			output->fill(player, streams);
			SDL_Delay(5);
		}
		check(player.sounds() == 0 || player.tones() == 0, "what is queued is played");
		output->drop();
	}
	SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "none of these");
	check(!audio::Output::create(), "no device is an error");
}

}  // namespace

int main() {
	testSamples();
	testParse();
	testVolume();
	testPitch();
	testOscillator();
	testGrains();
	testTime();
	testEnvelope();
	testLimits();
	testStreamFile();
	testStreams();
	testDecoder();
	testList();
	testInlineList();
	testMissionLists();
	testPlaces();
	testPlaced();
	testOutput();
	if (failures == 0) {
		std::puts("sound: ok");
	}
	return failures == 0 ? 0 : 1;
}
