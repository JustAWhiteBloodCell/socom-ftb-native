#pragma once

#include <array>
#include <map>
#include <memory>

#include "formats/sound_bank.h"

namespace socom::audio {

constexpr std::uint32_t kRate = 44'100;

// The SPU's envelope of a tone, from 0 to 32767, one step a sample at 48,000 Hz.
class Envelope {
public:
	Envelope() = default;
	Envelope(std::uint16_t word1, std::uint16_t word2) : word1_(word1), word2_(word2) {}

	void step();
	void release();
	[[nodiscard]] std::int32_t level() const { return level_; }
	[[nodiscard]] bool done() const { return phase_ == Phase::Release && level_ == 0; }

private:
	enum class Phase : std::uint8_t { Attack, Decay, Sustain, Release };
	void move(unsigned shift, std::int32_t amount, bool exponential);

	std::uint16_t word1_ = 0, word2_ = 0;
	Phase phase_ = Phase::Attack;
	std::int32_t level_ = 0;
	std::uint32_t waited_ = 0;
};

// Plays sounds of banks: runs their grains and mixes their tones. docs/re/sound-banks.md. Not part of the simulation.
// Not for several threads at once: whoever fills a device from another has to guard it.
class Player {
public:
	explicit Player(std::uint32_t seed = 1) : random_(seed == 0 ? 1 : seed) {}

	// Names are looked up in the banks that were added first.
	void add(std::shared_ptr<const formats::SoundBank> bank);
	// Plays a sound, at a part of its volume and turned by degrees. False if no bank has it, or too many are playing.
	bool play(std::string_view name, float volume = 1, int pan = 0);
	// The same by the hash of its name.
	// tag: for what is done later to it and what it plays; 0 is none.
	bool play(std::uint32_t name, float volume = 1, int pan = 0, std::uint32_t tag = 0);
	// Makes what has a tag as loud as that, and turns it.
	void place(std::uint32_t tag, float volume, int pan);
	void stop(std::uint32_t tag);
	[[nodiscard]] bool playing(std::uint32_t tag) const;
	void stop();
	// Writes frames of two samples, left and right, from -1 to 1.
	void mix(std::span<float> out);

	[[nodiscard]] std::size_t sounds() const { return sounds_.size(); }
	[[nodiscard]] std::size_t tones() const;
	// Sounds and kinds of grains that were to be played and are not, and how often.
	[[nodiscard]] const std::map<std::string, std::uint32_t, std::less<>> &undone() const { return undone_; }

private:
	struct Oscillator {
		const formats::SoundOscillator *what = nullptr;
		std::uint32_t phase = 0;
	};
	struct Voice {
		const formats::SoundTone *tone = nullptr;
		const formats::SoundSamples *samples = nullptr;
		Envelope envelope;
		double place = 0, pitch = 1, owed = 0;
		float own = 0;  // volume of the tone, before who plays it
		int pan = 0;
		float left = 0, right = 0;
		bool over = false;
	};
	struct Running {
		const formats::SoundBank *bank = nullptr;
		const formats::BankSound *sound = nullptr;
		float volume = 1, part = 1;  // of who asks, and of another sound that plays it
		int pan = 0, depth = 0;
		std::uint32_t tag = 0;
		std::size_t at = 0;
		std::uint32_t wait = 0;
		bool waited = false;  // what the grain at hand waits for is in wait
		std::optional<std::size_t> loop;
		std::size_t groupEnd = 0, groupNext = 0;  // of a chosen group: where it ends, and what comes then
		std::map<std::size_t, std::uint32_t> cycles;
		std::array<std::int8_t, 8> registers{};
		int bend = 0;
		std::array<Oscillator, 4> oscillators{};
		std::vector<Voice> voices;
		bool over = false;
	};
	struct Place {
		const formats::SoundBank *bank = nullptr;
		const formats::BankSound *sound = nullptr;
	};

	[[nodiscard]] Place find(std::string_view name) const;
	bool start(Place place, float volume, int pan, int depth, float part = 1, std::uint32_t tag = 0);
	// How far an oscillator of the target is out, from -1 to 1 times its depth; nothing without one.
	[[nodiscard]] static float swing(const Running &running, std::uint8_t target);
	static void turn(Voice &voice, const Running &running);
	void tick(Running &running);
	void run(Running &running, const formats::SoundGrain &grain);
	void choose(Running &running, std::uint32_t value, bool cycle);
	void tone(Running &running, const formats::SoundTone &tone);
	static void sample(Voice &voice, float &left, float &right);
	[[nodiscard]] std::int8_t *registerOf(Running &running, std::uint32_t index);
	[[nodiscard]] int between(int low, int high);
	void undo(const std::string &what);

	std::vector<std::shared_ptr<const formats::SoundBank>> banks_;
	std::vector<Running> sounds_, fresh_;
	std::array<std::int8_t, 4> shared_{};
	std::uint32_t random_;
	std::uint32_t owed_ = 0;  // of a tick, in samples times 3
	std::map<std::string, std::uint32_t, std::less<>> undone_;
};

}  // namespace socom::audio
