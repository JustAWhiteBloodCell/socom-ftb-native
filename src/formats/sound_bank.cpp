#include "formats/sound_bank.h"

#include <algorithm>
#include <array>
#include <map>

#include "formats/bytes.h"
#include "formats/names.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x18, kBlockHeader = 0x40, kSound = 12, kGrain = 8, kTone = 24, kChild = 32, kOscillator = 16, kNames = 0x98, kName = 20;
constexpr std::size_t kLine = 16;
constexpr std::uint32_t kMagic = 0x6B6C4253;  // SBlk
// Tones may share samples and overlap. No bank has them more than this many times over, so a small file cannot become much.
constexpr std::size_t kMostOverlap = 4;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "sound bank: " + what}; }
Error unsupported(const std::string &what) { return Error{ErrorCode::Unsupported, "sound bank: " + what}; }

std::uint16_t le16(std::span<const std::byte> bytes, std::size_t at) {
	return static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[at]) | (std::to_integer<unsigned>(bytes[at + 1]) << 8));
}

std::uint8_t byteAt(std::span<const std::byte> bytes, std::size_t at) { return std::to_integer<std::uint8_t>(bytes[at]); }

// Visible characters up to a zero or the end.
std::string textAt(std::span<const std::byte> bytes) {
	std::string out;
	for (const std::byte b : bytes) {
		const char c = std::to_integer<char>(b);
		if (c == 0) {
			break;
		}
		out.push_back(c > ' ' && c < 0x7F ? c : '?');
	}
	return out;
}

bool within(std::size_t offset, std::size_t size, std::size_t room) { return offset <= room && size <= room - offset; }

// What is read of a bank, and how far it is.
struct Reader {
	std::span<const std::byte> block, samples;
	std::size_t parts = 0, end = 0;  // of the block
	SoundBank bank{};
	std::map<std::uint32_t, std::uint32_t> tones{}, children{};                     // by their offsets
	std::map<std::pair<std::uint32_t, std::uint32_t>, std::size_t> decoded{};  // by offset and size
	std::size_t total = 0;

	std::expected<std::span<const std::byte>, Error> part(std::uint32_t offset, std::size_t size) const {
		if (!within(offset, size, end - parts)) {
			return std::unexpected(corrupt("a part is outside the block"));
		}
		return block.subspan(parts + offset, size);
	}

	std::expected<std::uint32_t, Error> tone(std::uint32_t offset) {
		if (const auto found = tones.find(offset); found != tones.end()) {
			return found->second;
		}
		const auto raw = part(offset, kTone);
		if (!raw) {
			return std::unexpected(raw.error());
		}
		SoundTone out;
		out.volume = static_cast<std::int8_t>(byteAt(*raw, 1));
		out.note = static_cast<std::int8_t>(byteAt(*raw, 2));
		out.fine = static_cast<std::int8_t>(byteAt(*raw, 3));
		out.pan = static_cast<std::int16_t>(le16(*raw, 4));
		out.bendDown = byteAt(*raw, 8);
		out.bendUp = byteAt(*raw, 9);
		out.envelope1 = le16(*raw, 10);
		out.envelope2 = le16(*raw, 12);
		// Notes above zero are on no disc, and measured otherwise than those below.
		if (out.note >= 0) {
			return std::unexpected(unsupported("a tone's center note is not negative"));
		}
		const std::uint32_t at = le32(*raw, 16), size = le32(*raw, 20);
		if (!within(at, size, samples.size())) {
			return std::unexpected(corrupt("samples are outside the file"));
		}
		auto [place, fresh] = decoded.try_emplace({at, size}, bank.samples.size());
		if (fresh) {
			total += size;
			if (total > kMostOverlap * samples.size()) {
				return std::unexpected(corrupt("samples overlap too often"));
			}
			auto made = decodeSound(samples.subspan(at, size));
			if (!made) {
				return std::unexpected(made.error());
			}
			bank.samples.push_back(std::move(*made));
		}
		out.samples = place->second;
		bank.tones.push_back(out);
		return tones[offset] = static_cast<std::uint32_t>(bank.tones.size() - 1);
	}

	std::expected<std::uint32_t, Error> child(std::uint32_t offset, std::size_t sounds) {
		if (const auto found = children.find(offset); found != children.end()) {
			return found->second;
		}
		const auto raw = part(offset, kChild);
		if (!raw) {
			return std::unexpected(raw.error());
		}
		SoundChild out{static_cast<std::int32_t>(le32(*raw, 0)), static_cast<std::int32_t>(le32(*raw, 12)), textAt(raw->subspan(16))};
		if (out.index < -1 || (out.index >= 0 && static_cast<std::size_t>(out.index) >= sounds) || out.volume < 0 || out.volume > 127) {
			return std::unexpected(corrupt("a sound that another plays"));
		}
		bank.children.push_back(std::move(out));
		return children[offset] = static_cast<std::uint32_t>(bank.children.size() - 1);
	}

	std::expected<std::uint32_t, Error> oscillator(std::uint32_t offset) {
		const auto raw = part(offset, kOscillator);
		if (!raw) {
			return std::unexpected(raw.error());
		}
		bank.oscillators.push_back({byteAt(*raw, 0), byteAt(*raw, 1), byteAt(*raw, 3), le16(*raw, 6), le16(*raw, 10), le32(*raw, 12)});
		return static_cast<std::uint32_t>(bank.oscillators.size() - 1);
	}

	std::expected<SoundGrain, Error> grain(std::size_t at, std::size_t sounds) {
		const std::uint32_t word = le32(block, at);
		SoundGrain out{static_cast<std::uint8_t>(word >> 24), word & 0xFFFFFF, le32(block, at + 4)};
		if (out.wait > 0x7FFFFFFF) {
			return std::unexpected(corrupt("a wait is below zero"));
		}
		std::expected<std::uint32_t, Error> value = out.value;
		switch (out.kind) {
		case SoundBank::Tone:
		case SoundBank::ToneToo: value = tone(out.value); break;
		case SoundBank::Play:
		case SoundBank::StopOther: value = child(out.value, sounds); break;
		case SoundBank::Oscillator: value = oscillator(out.value); break;
		case SoundBank::Nothing: case SoundBank::Loop: case SoundBank::LoopEnd: case SoundBank::LoopOn: case SoundBank::Stop: case SoundBank::Choose:
		case SoundBank::WaitRandom: case SoundBank::BendRandom: case SoundBank::Bend: case SoundBank::BendMore: case SoundBank::Set: case SoundBank::SetRandom:
		case SoundBank::Increase: case SoundBank::Decrease: case SoundBank::Test: case SoundBank::Marker: case SoundBank::GoTo: case SoundBank::GoToRandom:
		case SoundBank::WaitForTones: case SoundBank::Cycle: case SoundBank::Add: case SoundBank::Release: case SoundBank::OnStop: case SoundBank::Copy: break;
		default: return std::unexpected(unsupported("grain of kind " + std::to_string(out.kind)));
		}
		if (!value) {
			return std::unexpected(value.error());
		}
		out.value = *value;
		return out;
	}
};

}  // namespace

const BankSound *SoundBank::find(std::string_view name) const {
	const auto found = std::ranges::find(sounds, name, &BankSound::name);
	return name.empty() || found == sounds.end() ? nullptr : &*found;
}

std::expected<SoundSamples, Error> decodeSound(std::span<const std::byte> lines) {
	// In 64ths, as the format has them.
	constexpr std::array<std::array<int, 2>, 5> kFilters{{{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}}};
	constexpr unsigned kLastShift = 12;
	constexpr std::uint8_t kEnds = 1, kLoops = 2, kLoopStarts = 4;
	if (lines.empty() || lines.size() % kLine != 0) {
		return std::unexpected(corrupt("samples are not whole lines"));
	}
	SoundSamples out;
	out.values.reserve(lines.size() / kLine * 28);
	std::array<int, 2> before{};
	for (std::size_t at = 0; at < lines.size(); at += kLine) {
		const unsigned head = std::to_integer<unsigned>(lines[at]), filter = head >> 4, shift = head & 15u;
		const std::uint8_t flags = byteAt(lines, at + 1);
		if (filter >= kFilters.size() || shift > kLastShift) {
			return std::unexpected(corrupt("a line of samples"));
		}
		// The start of a loop counts only with the flag that loops.
		if ((flags & kLoopStarts) != 0 && (flags & kLoops) != 0) {
			out.loop = out.values.size();
		}
		for (std::size_t i = 0; i < 28; ++i) {
			const unsigned nibble = (std::to_integer<unsigned>(lines[at + 2 + i / 2]) >> (i % 2 * 4)) & 15u;
			const int fresh = (static_cast<int>(nibble ^ 8u) - 8) * 4096 / (1 << shift);
			const int value = std::clamp(fresh + (before[0] * kFilters[filter][0] + before[1] * kFilters[filter][1]) / 64, -32768, 32767);
			before = {value, before[0]};
			out.values.push_back(static_cast<std::int16_t>(value));
		}
		if ((flags & kEnds) != 0) {
			if ((flags & kLoops) == 0) {
				out.loop.reset();
			}
			return out;
		}
	}
	return std::unexpected(corrupt("samples without an end"));
}

std::expected<SoundBank, Error> parseSoundBank(std::span<const std::byte> bytes) {
	if (bytes.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	if (le32(bytes, 0) != 3 || le32(bytes, 4) != 2) {
		return std::unexpected(unsupported("not a known header"));
	}
	const std::size_t at = le32(bytes, 8), size = le32(bytes, 12), samplesAt = le32(bytes, 16), samplesSize = le32(bytes, 20);
	if (!within(at, size, bytes.size()) || !within(samplesAt, samplesSize, bytes.size()) || size < kBlockHeader) {
		return std::unexpected(corrupt("a part is outside the file"));
	}
	Reader reader{bytes.subspan(at, size), bytes.subspan(samplesAt, samplesSize)};
	const auto block = reader.block;
	if (le32(block, 0) != kMagic || le32(block, 4) != 3) {
		return std::unexpected(unsupported("not a known block"));
	}
	const std::size_t sounds = le16(block, 0x16), grains = le16(block, 0x18);
	const std::size_t soundsAt = le32(block, 0x1C), grainsAt = le32(block, 0x20), names = le32(block, 0x38);
	reader.parts = le32(block, 0x34);
	reader.end = names == 0 ? block.size() : names;
	if (!within(soundsAt, sounds * kSound, block.size()) || !within(grainsAt, grains * kGrain, block.size()) || reader.end > block.size() || reader.parts > reader.end ||
		(names != 0 && !within(names, kNames, block.size()))) {
		return std::unexpected(corrupt("a table is outside the block"));
	}
	for (std::size_t i = 0; i < sounds; ++i) {
		const auto raw = block.subspan(soundsAt + i * kSound, kSound);
		BankSound sound;
		sound.volume = byteAt(raw, 0);
		sound.group = byteAt(raw, 1);
		sound.pan = static_cast<std::int16_t>(le16(raw, 2));
		const std::size_t count = byteAt(raw, 4), first = le32(raw, 8);
		if (sound.volume > 127) {
			return std::unexpected(corrupt("a sound's volume"));
		}
		// That of a sound without grains says nothing.
		if (count > 0 && (first % kGrain != 0 || !within(first / kGrain, count, grains))) {
			return std::unexpected(corrupt("a sound's grains are outside the table"));
		}
		for (std::size_t k = 0; k < count; ++k) {
			auto grain = reader.grain(grainsAt + first + k * kGrain, sounds);
			if (!grain) {
				return std::unexpected(grain.error());
			}
			sound.grains.push_back(*grain);
		}
		reader.bank.sounds.push_back(std::move(sound));
	}
	for (std::size_t place = names + kNames; names != 0 && within(place, kName, block.size()); place += kName) {
		const std::string name = textAt(block.subspan(place, 16));
		const std::size_t index = le32(block, place + 16);
		if (!name.empty()) {
			if (index >= sounds) {
				return std::unexpected(corrupt("a name of no sound"));
			}
			reader.bank.sounds[index].name = name;
			reader.bank.sounds[index].hash = nameHash(name);
		}
	}
	return std::move(reader.bank);
}

}  // namespace socom::formats
