// Banks of sounds that are made here, and what the player makes of them.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

#include "audio/output.h"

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
Bytes bankOf(const std::vector<Sound> &sounds, const std::vector<Tone> &tones, const std::string &child = ".B") {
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

// Without a device of the system's.
void testOutput() {
	SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
	{
		auto output = audio::Output::create();
		if (!output) {
			check(false, "a device: " + output.error());
			return;
		}
		audio::Player player;
		player.add(parsed(bankOf({{".A", {{1, 0}}}}, {Tone{.lines = 2}})));
		player.play(".A");
		for (int i = 0; i < 50 && player.sounds() > 0; ++i) {
			output->fill(player);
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
	testGrains();
	testTime();
	testEnvelope();
	testLimits();
	testOutput();
	if (failures == 0) {
		std::puts("sound: ok");
	}
	return failures == 0 ? 0 : 1;
}
