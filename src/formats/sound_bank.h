#pragma once

#include <optional>

#include "formats/source.h"

namespace socom::formats {

// docs/re/sound-banks.md

// Samples of one sound, at 16 bits. Plays to its end, or back to where its loop starts.
struct SoundSamples {
	std::vector<std::int16_t> values;
	std::optional<std::size_t> loop;
};

struct SoundTone {
	std::int8_t volume = 0;  // below zero: a register's
	std::int16_t pan = 0;    // degrees; below zero: a register's
	std::int8_t note = 0, fine = 0;
	std::uint8_t bendDown = 0, bendUp = 0;  // semitones
	std::uint16_t envelope1 = 0, envelope2 = 0;
	std::size_t samples = 0;  // of the bank's
};

// What makes a sound waver.
struct SoundOscillator {
	std::uint8_t which = 0, target = 0, shape = 0;
	std::uint16_t depth = 0;  // in 1024ths
	std::uint16_t start = 0;  // in 2048ths of a turn
	std::uint32_t step = 0;   // of a turn of 2048 times 65536, each tick
};

// Another sound that one plays.
struct SoundChild {
	std::int32_t volume = 0;
	std::int32_t index = -1;  // of the same bank, or -1
	std::string name;
};

struct SoundGrain {
	std::uint8_t kind = 0;
	std::uint32_t value = 0;  // 24 bits; of tones, children and oscillators their index in the bank
	std::uint32_t wait = 0;   // ticks before it
};

struct BankSound {
	std::string name;  // with its first character, as ".SLIDE". Empty in a bank without names
	std::uint32_t hash = 0;  // of its name; of a bank without names the list of sounds has it
	std::uint8_t volume = 0, group = 0;
	std::int16_t pan = 0;
	std::vector<SoundGrain> grains;
};

struct SoundBank {
	// The kinds of grains.
	enum Kind : std::uint8_t {
		Tone = 1, Oscillator = 4, Play = 5, StopOther = 6, ToneToo = 9, Nothing = 20, Loop = 21, LoopEnd = 22, LoopOn = 23, Stop = 24, Choose = 25, WaitRandom = 26,
		BendRandom = 27, Bend = 28, BendMore = 29, Set = 30, SetRandom = 31, Increase = 32, Decrease = 33, Test = 34, Marker = 35, GoTo = 36, GoToRandom = 37,
		WaitForTones = 38, Cycle = 39, Add = 40, Release = 41, OnStop = 43, Copy = 44,
	};

	std::vector<BankSound> sounds;
	std::vector<SoundTone> tones;
	std::vector<SoundChild> children;
	std::vector<SoundOscillator> oscillators;
	std::vector<SoundSamples> samples;

	[[nodiscard]] const BankSound *find(std::string_view name) const;
};

[[nodiscard]] std::expected<SoundBank, Error> parseSoundBank(std::span<const std::byte> bytes);

// Lines of the PlayStation's ADPCM, 16 bytes to 28 samples.
[[nodiscard]] std::expected<SoundSamples, Error> decodeSound(std::span<const std::byte> lines);

}  // namespace socom::formats
