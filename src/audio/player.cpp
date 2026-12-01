#include "audio/player.h"

#include <algorithm>
#include <cmath>
#include <numbers>


namespace socom::audio {

namespace {

using formats::SoundBank;
using formats::SoundGrain;

// Three ticks in 512 samples.
constexpr std::uint32_t kTickSamples = 512, kTicks = 3;
constexpr std::int32_t kFull = 32'767;
// So that no bank, however made, keeps a program busy for long.
constexpr std::size_t kMostGrains = 256, kMostSounds = 64, kMostVoices = 64;
constexpr int kDeepest = 4;
constexpr std::size_t kMostUndone = 64;

float square(int v) { return static_cast<float>(v * v / 127) / 127.0F; }

int signedOf(std::uint32_t value, unsigned byte) { return static_cast<std::int8_t>((value >> (8 * byte)) & 0xFF); }

int signed24(std::uint32_t value) { return static_cast<int>(value ^ 0x800000) - 0x800000; }

// What oscillators change.
constexpr std::uint8_t kVolume = 1, kPan = 2, kPitch = 3, kBend = 4;
constexpr std::uint8_t kSine = 1, kTriangle = 3, kSaw = 4;
constexpr std::uint32_t kTurn = 2048U << 16U;

double pitchOf(const formats::SoundTone &tone, double bend, double semitones) {
	constexpr double kMiddle = 4463.2 / 4096;  // for a note of 60
	const double turned = bend >= 0 ? bend / 127.0 * tone.bendUp : bend / 128.0 * tone.bendDown;
	return kMiddle * std::pow(2.0, (60 + tone.note + tone.fine / 128.0 + turned + semitones) / 12);
}

}  // namespace

void Envelope::move(unsigned shift, std::int32_t amount, bool exponential) {
	constexpr std::int32_t kSlower = 0x6000;
	std::uint32_t cycles = 1U << (shift > 11 ? shift - 11 : 0);
	std::int32_t step = amount * (1 << (shift < 11 ? 11 - shift : 0));
	if (exponential && amount > 0 && level_ > kSlower) {
		cycles *= 4;
	}
	if (++waited_ < cycles) {
		return;
	}
	waited_ = 0;
	if (exponential && amount < 0) {
		step = static_cast<std::int32_t>((static_cast<std::int64_t>(step) * level_) >> 15);
	}
	level_ = std::clamp(level_ + step, 0, kFull);
}

void Envelope::step() {
	const auto bits = [](std::uint16_t word, unsigned at, unsigned count) { return (static_cast<unsigned>(word) >> at) & ((1U << count) - 1); };
	const auto amount = [](unsigned index, bool down) { return down ? -8 + static_cast<std::int32_t>(index) : 7 - static_cast<std::int32_t>(index); };
	switch (phase_) {
	case Phase::Attack:
		// The rate that is all ones never moves.
		if (bits(word1_, 8, 7) != 0x7F) {
			move(bits(word1_, 10, 5), amount(bits(word1_, 8, 2), false), bits(word1_, 15, 1) != 0);
		}
		if (level_ == kFull) {
			phase_ = Phase::Decay;
			waited_ = 0;
		}
		break;
	case Phase::Decay:
		move(bits(word1_, 4, 4), -8, true);
		if (level_ <= static_cast<std::int32_t>(bits(word1_, 0, 4) + 1) * 0x800) {
			phase_ = Phase::Sustain;
			waited_ = 0;
		}
		break;
	case Phase::Sustain:
		if (bits(word2_, 6, 7) != 0x7F) {
			const bool down = bits(word2_, 14, 1) != 0;
			move(bits(word2_, 8, 5), amount(bits(word2_, 6, 2), down), bits(word2_, 15, 1) != 0);
		}
		break;
	case Phase::Release:
		if (bits(word2_, 0, 5) != 0x1F) {
			move(bits(word2_, 0, 5), -8, bits(word2_, 5, 1) != 0);
		}
		break;
	}
}

void Envelope::release() {
	phase_ = Phase::Release;
	waited_ = 0;
}

void Player::add(std::shared_ptr<const formats::SoundBank> bank) { banks_.push_back(std::move(bank)); }

Player::Place Player::find(std::string_view name) const {
	for (const auto &bank : banks_) {
		if (const formats::BankSound *sound = bank->find(name)) {
			return {bank.get(), sound};
		}
	}
	return {};
}

bool Player::play(std::string_view name, float volume, int pan) {
	const Place place = find(name);
	if (place.sound == nullptr) {
		undo("sound " + std::string(name));
		return false;
	}
	return start(place, volume, pan, 0);
}

bool Player::play(std::uint32_t name, float volume, int pan, std::uint32_t tag) {
	for (const auto &bank : banks_) {
		const auto found = std::ranges::find_if(bank->sounds, [&](const formats::BankSound &sound) { return name != 0 && sound.hash == name; });
		if (found != bank->sounds.end()) {
			return start({bank.get(), &*found}, volume, pan, 0, 1, tag);
		}
	}
	undo("a sound that is in no bank that is loaded");
	return false;
}

void Player::place(std::uint32_t tag, float volume, int pan) {
	for (auto *list : {&sounds_, &fresh_}) {
		for (Running &running : *list) {
			if (tag != 0 && running.tag == tag) {
				running.volume = volume;
				running.pan = pan;
				for (Voice &voice : running.voices) {
					turn(voice, running);
				}
			}
		}
	}
}

void Player::stop(std::uint32_t tag) {
	for (auto *list : {&sounds_, &fresh_}) {
		std::erase_if(*list, [&](const Running &running) { return tag != 0 && running.tag == tag; });
	}
}

bool Player::playing(std::uint32_t tag) const {
	const auto has = [&](const std::vector<Running> &list) { return std::ranges::contains(list, tag, &Running::tag); };
	return tag != 0 && (has(sounds_) || has(fresh_));
}

bool Player::start(Place place, float volume, int pan, int depth, float part, std::uint32_t tag) {
	if (sounds_.size() + fresh_.size() >= kMostSounds || depth > kDeepest) {
		return false;
	}
	Running running;
	running.bank = place.bank;
	running.sound = place.sound;
	running.volume = volume;
	running.pan = pan;
	running.depth = depth;
	running.part = part;
	running.tag = tag;
	fresh_.push_back(std::move(running));
	return true;
}

void Player::stop() {
	sounds_.clear();
	fresh_.clear();
}

std::size_t Player::tones() const {
	std::size_t out = 0;
	for (const Running &running : sounds_) {
		out += running.voices.size();
	}
	return out;
}

void Player::undo(const std::string &what) {
	if (undone_.size() < kMostUndone || undone_.contains(what)) {
		++undone_[what];
	}
}

int Player::between(int low, int high) {
	// xorshift32: any will do, as nothing but what is heard depends on it.
	random_ ^= random_ << 13;
	random_ ^= random_ >> 17;
	random_ ^= random_ << 5;
	return high <= low ? low : low + static_cast<int>(random_ % static_cast<std::uint32_t>(high - low + 1));
}

std::int8_t *Player::registerOf(Running &running, std::uint32_t index) {
	const int at = signedOf(index, 0);
	if (at >= 0 && static_cast<std::size_t>(at) < running.registers.size()) {
		return &running.registers[static_cast<std::size_t>(at)];
	}
	if (at < 0 && static_cast<std::size_t>(-at) <= shared_.size()) {
		return &shared_[static_cast<std::size_t>(-at - 1)];
	}
	undo("register " + std::to_string(at));
	return nullptr;
}

void Player::tone(Running &running, const formats::SoundTone &tone) {
	if (tones() >= kMostVoices) {
		return;
	}
	const auto own = [&](int value) { return static_cast<int>(running.registers[static_cast<std::size_t>(-value - 1)]); };
	constexpr int kLastRegister = -4, kRandom = -5;
	int volume = tone.volume, pan = tone.pan;
	if (volume < 0) {
		volume = volume >= kLastRegister ? std::max(0, own(volume)) : volume == kRandom ? between(0, 127) : 127;
	}
	if (pan < 0 && pan >= kRandom) {
		pan = pan == kRandom ? between(0, 359) : own(pan) * 360 / 127;
	}
	Voice voice;
	voice.tone = &tone;
	voice.samples = &running.bank->samples[tone.samples];
	voice.envelope = Envelope(tone.envelope1, tone.envelope2);
	voice.own = square(volume);
	voice.pan = pan;
	turn(voice, running);
	running.voices.push_back(voice);
}

float Player::swing(const Running &running, std::uint8_t target) {
	for (const Oscillator &one : running.oscillators) {
		if (one.what == nullptr || one.what->target != target) {
			continue;
		}
		constexpr float kWhole = 1024;
		const float turn = static_cast<float>(one.phase % kTurn) / static_cast<float>(kTurn), depth = std::min(static_cast<float>(one.what->depth) / kWhole, 1.0F);
		const float wave = one.what->shape == kSine ? std::cos(2 * std::numbers::pi_v<float> * turn)
			: one.what->shape == kTriangle ? (turn < 0.25F ? 4 * turn : turn < 0.75F ? 2 - 4 * turn : 4 * turn - 4) : turn < 0.5F ? 2 * turn : 2 * turn - 2;
		// Volumes are only made less.
		return depth * (target == kVolume ? (1 - wave) / 2 : wave);
	}
	return 0;
}

void Player::turn(Voice &voice, const Running &running) {
	constexpr float kHalfTurn = 180;
	int pan = (voice.pan + running.sound->pan + running.pan + static_cast<int>(kHalfTurn * swing(running, kPan))) % 360;
	pan += pan > 180 ? -360 : pan < -180 ? 360 : 0;
	// What is behind is heard as what is in front.
	const int folded = pan > 90 ? 180 - pan : pan < -90 ? -180 - pan : pan;
	const float angle = (45.0F + static_cast<float>(folded) / 2) * std::numbers::pi_v<float> / 180;
	// Only a part of the sound's volume is left at the end of its swing.
	const float swung = swing(running, kVolume);
	const int volume = static_cast<int>(static_cast<float>(running.sound->volume) * (1 - std::abs(swung)));
	const float full = running.volume * running.part * square(volume) * voice.own;
	voice.left = full * std::cos(angle);
	voice.right = full * std::sin(angle);
}

void Player::choose(Running &running, std::uint32_t value, bool cycle) {
	const std::size_t groups = value & 0xFF, size = (value >> 8) & 0xFF, first = running.at;
	if (groups == 0) {
		return;
	}
	std::size_t which = 0;
	if (cycle) {
		std::uint32_t &next = running.cycles[first];
		which = next % groups;
		++next;
	} else {
		which = static_cast<std::size_t>(between(0, static_cast<int>(groups) - 1));
	}
	running.at = first + which * size;
	running.groupEnd = running.at + size;
	running.groupNext = first + groups * size;
}

void Player::run(Running &running, const SoundGrain &grain) {
	const std::uint32_t value = grain.value;
	const auto marker = [&](int wanted) {
		const auto &grains = running.sound->grains;
		const auto found = std::ranges::find_if(grains, [&](const SoundGrain &g) { return g.kind == SoundBank::Marker && signed24(g.value) == wanted; });
		if (found != grains.end()) {
			running.at = static_cast<std::size_t>(found - grains.begin());
			running.groupEnd = running.groupNext = 0;
		}
	};
	const auto change = [&](std::uint32_t index, auto with) {
		if (std::int8_t *one = registerOf(running, index)) {
			*one = static_cast<std::int8_t>(std::clamp(with(static_cast<int>(*one)), -128, 127));
		}
	};
	switch (grain.kind) {
	case SoundBank::Tone:
	case SoundBank::ToneToo: tone(running, running.bank->tones[value]); break;
	case SoundBank::Play: {
		const formats::SoundChild &child = running.bank->children[value];
		const Place place = child.index >= 0 ? Place{running.bank, &running.bank->sounds[static_cast<std::size_t>(child.index)]} : find(child.name);
		if (place.sound == nullptr) {
			undo("sound " + child.name);
		} else {
			start(place, running.volume, running.pan, running.depth + 1, running.part * square(child.volume), running.tag);
		}
		break;
	}
	case SoundBank::Nothing:
	case SoundBank::OnStop:  // where one goes on that is ended, which is not done
	case SoundBank::Marker: break;
	case SoundBank::Loop: running.loop = running.at; break;
	case SoundBank::LoopEnd:
		if (running.loop) {
			running.at = *running.loop;
			running.groupEnd = running.groupNext = 0;
		}
		break;
	case SoundBank::Stop:
		running.over = true;
		running.voices.clear();
		break;
	case SoundBank::Choose: choose(running, value, false); break;
	case SoundBank::Cycle: choose(running, value, true); break;
	case SoundBank::WaitRandom: running.wait += static_cast<std::uint32_t>(between(0, static_cast<int>(value))); break;
	case SoundBank::BendRandom: {
		const int most = std::min(signed24(value), 127);
		running.bend = between(-most, most);
		break;
	}
	case SoundBank::Bend: running.bend = std::clamp(signed24(value), -128, 127); break;
	case SoundBank::BendMore: running.bend = std::clamp(running.bend + signedOf(value, 0), -128, 127); break;
	case SoundBank::Oscillator: {
		const formats::SoundOscillator &what = running.bank->oscillators[value];
		const bool known = what.target >= kVolume && what.target <= kBend && (what.shape == kSine || what.shape == kTriangle || what.shape == kSaw);
		if (what.which >= running.oscillators.size() || !known) {
			undo("an oscillator of another kind");
			break;
		}
		running.oscillators[what.which] = {&what, (what.start % 2048U) << 16U};
		break;
	}
	case SoundBank::Add: change(value >> 8, [&](int now) { return now + signedOf(value, 0); }); break;
	case SoundBank::Copy:
		if (const std::int8_t *from = registerOf(running, value)) {
			const int copied = *from;
			change(value >> 8, [&](int) { return copied; });
		}
		break;
	case SoundBank::Set: change(value, [&](int) { return signedOf(value, 1); }); break;
	case SoundBank::SetRandom: change(value, [&](int) { return between(signedOf(value, 1), signedOf(value, 2)); }); break;
	case SoundBank::Increase: change(value, [](int now) { return now + 1; }); break;
	case SoundBank::Decrease: change(value, [](int now) { return now - 1; }); break;
	case SoundBank::Test: {
		const std::int8_t *one = registerOf(running, value);
		const int how = signedOf(value, 1), with = signedOf(value, 2);
		const bool runs = one != nullptr && (how == 0 ? *one < with : how == 1 ? *one == with : how == 2 ? *one > with : true);
		running.at += runs ? 0 : 1;
		break;
	}
	case SoundBank::GoTo: marker(signed24(value)); break;
	case SoundBank::GoToRandom: marker(between(signedOf(value, 0), signedOf(value, 1))); break;
	case SoundBank::Release:
		for (Voice &voice : running.voices) {
			voice.envelope.release();
		}
		break;
	default: undo("grain of kind " + std::to_string(grain.kind)); break;
	}
}

void Player::tick(Running &running) {
	const auto &grains = running.sound->grains;
	for (std::size_t done = 0; !running.over && done < kMostGrains; ++done) {
		if (running.groupNext != 0 && running.at == running.groupEnd) {
			running.at = running.groupNext;
			running.groupEnd = running.groupNext = 0;
		}
		if (running.at >= grains.size()) {
			running.over = running.voices.empty();
			return;
		}
		const SoundGrain &grain = grains[running.at];
		if (!running.waited) {
			running.wait += grain.wait;
			running.waited = true;
		}
		if (running.wait > 0) {
			--running.wait;
			return;
		}
		if (grain.kind == SoundBank::WaitForTones && !running.voices.empty()) {
			return;
		}
		running.waited = false;
		++running.at;
		if (grain.kind != SoundBank::WaitForTones) {
			run(running, grain);
		}
	}
}

void Player::sample(Voice &voice, float &left, float &right) {
	const auto &values = voice.samples->values;
	const std::size_t at = static_cast<std::size_t>(voice.place);
	const auto next = at + 1 < values.size() ? at + 1 : voice.samples->loop.value_or(at);
	const float part = static_cast<float>(voice.place - static_cast<double>(at));
	const float value = static_cast<float>(values[at]) * (1 - part) + static_cast<float>(values[next]) * part;
	const float level = value / 32768.0F * static_cast<float>(voice.envelope.level()) / static_cast<float>(kFull);
	left += level * voice.left;
	right += level * voice.right;
	voice.place += voice.pitch;
	const double size = static_cast<double>(values.size());
	if (voice.place >= size) {
		if (voice.samples->loop && *voice.samples->loop < values.size()) {
			const double start = static_cast<double>(*voice.samples->loop);
			voice.place = start + std::fmod(voice.place - start, size - start);
		} else {
			voice.over = true;
		}
	}
	// The envelope's clock is that of the SPU.
	for (voice.owed += 48'000.0 / kRate; voice.owed >= 1; voice.owed -= 1) {
		voice.envelope.step();
	}
	voice.over = voice.over || voice.envelope.done();
}

void Player::mix(std::span<float> out) {
	for (std::size_t i = 0; i + 1 < out.size(); i += 2) {
		if (owed_ < kTicks) {
			owed_ += kTickSamples;
			std::ranges::move(fresh_, std::back_inserter(sounds_));
			fresh_.clear();
			for (Running &running : sounds_) {
				tick(running);
				for (Oscillator &one : running.oscillators) {
					one.phase += one.what != nullptr ? one.what->step % kTurn : 0;
					one.phase %= kTurn;
				}
				// A bend is from -1 to 1, and pitch by octaves, four at most.
				constexpr double kMostBend = 127, kMostSemitones = 48;
				const double bend = std::clamp(running.bend + kMostBend * swing(running, kBend), -128.0, kMostBend), semitones = kMostSemitones * swing(running, kPitch);
				for (Voice &voice : running.voices) {
					voice.pitch = pitchOf(*voice.tone, bend, semitones);
					turn(voice, running);
				}
			}
			std::erase_if(sounds_, [](const Running &running) { return running.over && running.voices.empty(); });
		}
		owed_ -= kTicks;
		float left = 0, right = 0;
		for (Running &running : sounds_) {
			for (Voice &voice : running.voices) {
				sample(voice, left, right);
			}
			std::erase_if(running.voices, [](const Voice &voice) { return voice.over; });
		}
		out[i] = std::clamp(left, -1.0F, 1.0F);
		out[i + 1] = std::clamp(right, -1.0F, 1.0F);
	}
}

}  // namespace socom::audio
