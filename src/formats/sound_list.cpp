#include "formats/sound_list.h"

#include <algorithm>
#include <bit>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x60, kSettings = 20, kRecord = 32, kChoice = 0x44;
// The first words of the kinds. They differ from build to build, so another disc's list is refused.
constexpr std::uint32_t kBank = 0x912A28, kStream = 0x913148, kStreamToo = 0x9130A0, kChoiceOf = 0x913840, kTimed = 0x9133D8, kVoices = 0x9135F0;
constexpr unsigned kMusic = 0x20, kScene = 0x60;  // what scenes of a mission sound like
constexpr std::size_t kMostChoices = 64;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "list of sounds: " + what}; }

bool within(std::size_t offset, std::size_t size, std::size_t room) { return offset <= room && size <= room - offset; }

}  // namespace

std::expected<SoundList, Error> parseSoundList(std::span<const std::byte> bytes) {
	if (bytes.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t count = le32(bytes, 0), settingsAt = le32(bytes, 0x44), settings = le32(bytes, 0x48), table = le32(bytes, 0x4C);
	if (!within(settingsAt, settings * kSettings, bytes.size()) || !within(table, count * 4, bytes.size())) {
		return std::unexpected(corrupt("a table is outside"));
	}
	SoundList out;
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t at = le32(bytes, table + 4 * i);
		if (!within(at, kRecord, bytes.size())) {
			return std::unexpected(corrupt("a sound is outside"));
		}
		const std::size_t own = le32(bytes, at + 16);
		if (own < settingsAt || (own - settingsAt) % kSettings != 0 || (own - settingsAt) / kSettings >= settings) {
			return std::unexpected(corrupt("settings of a sound"));
		}
		ListedSound sound;
		sound.near = static_cast<float>(le32(bytes, own) >> 16);
		sound.far = static_cast<float>(le32(bytes, own + 4) & 0xFFFF);
		switch (le32(bytes, at)) {
		case kBank: sound.kind = ListedSound::Kind::Bank; break;
		case kStream:
		case kStreamToo: {
			sound.kind = ListedSound::Kind::Stream;
			sound.file = le32(bytes, at + 8);
			sound.text = le32(bytes, at + 12);
			sound.shown = static_cast<float>(std::to_integer<unsigned>(bytes[own + 7]));
			const unsigned family = std::to_integer<unsigned>(bytes[own + 9]);
			sound.part = family == kMusic ? ListedSound::Part::Music : family == kScene ? ListedSound::Part::Effects : ListedSound::Part::Speech;
			break;
		}
		case kVoices:
		case kChoiceOf: {
			sound.kind = ListedSound::Kind::Choice;
			if (!within(at, kChoice, bytes.size())) {
				return std::unexpected(corrupt("a choice is outside"));
			}
			const std::size_t begin = le32(bytes, at + 0x24), end = le32(bytes, at + 0x28);
			if (end < begin || (end - begin) % 4 != 0 || (end - begin) / 4 > kMostChoices || !within(begin, end - begin, bytes.size())) {
				return std::unexpected(corrupt("choices are outside"));
			}
			for (std::size_t k = begin; k < end; k += 4) {
				const std::size_t other = le32(bytes, k);
				if (!within(other, kRecord, bytes.size())) {
					return std::unexpected(corrupt("a choice of no sound"));
				}
				sound.choices.push_back(le32(bytes, other + 4));
			}
			break;
		}
		case kTimed: {
			sound.kind = ListedSound::Kind::Sequence;
			constexpr std::size_t kSteps = 0x34, kStep = 12;
			constexpr float kLongest = 600;
			if (!within(at, kSteps + 2 * kStep, bytes.size())) {
				return std::unexpected(corrupt("a sequence is outside"));
			}
			for (std::size_t k = at + kSteps; k < at + kSteps + 2 * kStep; k += kStep) {
				const std::size_t other = le32(bytes, k);
				const float wait = std::bit_cast<float>(le32(bytes, k + 4));
				if ((other != 0 && !within(other, kRecord, bytes.size())) || !(wait >= 0 && wait <= kLongest)) {
					return std::unexpected(corrupt("a step of a sequence"));
				}
				sound.steps.push_back({other == 0 ? 0 : le32(bytes, other + 4), wait});
			}
			break;
		}
		default: return std::unexpected(Error{ErrorCode::Unsupported, "list of sounds: a kind that is not known"});
		}
		out.insert_or_assign(le32(bytes, at + 4), std::move(sound));
	}
	return out;
}

std::expected<BankSounds, Error> parseBankSounds(std::span<const std::byte> bytes) {
	constexpr std::size_t kTable = 8, kList = 20, kSound = 16;
	const auto words = [&](std::size_t at, std::size_t begin, std::size_t end) -> std::expected<std::pair<std::size_t, std::size_t>, Error> {
		if (!within(at, end + 4, bytes.size())) {
			return std::unexpected(corrupt("sounds of banks"));
		}
		const std::size_t from = le32(bytes, at + begin), to = le32(bytes, at + end);
		if (to < from || (to - from) % 4 != 0 || to > bytes.size()) {
			return std::unexpected(corrupt("sounds of banks"));
		}
		return std::pair{from, to};
	};
	if (bytes.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const auto lists = words(le32(bytes, kTable), 0, 4);
	if (!lists) {
		return std::unexpected(lists.error());
	}
	BankSounds out;
	for (std::size_t k = lists->first; k < lists->second; k += 4) {
		const std::size_t list = le32(bytes, k);
		const auto own = words(list, 0, 4);
		if (!own || !within(list, kList, bytes.size())) {
			return std::unexpected(corrupt("sounds of a bank"));
		}
		auto &bank = out[le32(bytes, list + 16)];
		for (std::size_t m = own->first; m < own->second; m += 4) {
			const std::size_t at = le32(bytes, m);
			if (!within(at, kSound, bytes.size())) {
				return std::unexpected(corrupt("a sound of a bank"));
			}
			bank.insert_or_assign(le32(bytes, at + 12), le32(bytes, at));
		}
	}
	return out;
}

std::expected<std::map<std::uint32_t, Voice>, Error> parseVoices(std::span<const std::byte> bytes) {
	constexpr std::size_t kTypes = 0x24, kType = 0x4D4, kSounds = 0x14;
	const std::size_t begin = bytes.size() < kTypes + 8 ? bytes.size() + 1 : le32(bytes, kTypes), end = begin > bytes.size() ? 0 : le32(bytes, kTypes + 4);
	if (end < begin || end > bytes.size() || (end - begin) % 4 != 0) {
		return std::unexpected(corrupt("characters"));
	}
	std::map<std::uint32_t, Voice> out;
	for (std::size_t k = begin; k < end; k += 4) {
		const std::size_t at = le32(bytes, k);
		if (!within(at, kType, bytes.size())) {
			return std::unexpected(corrupt("a character"));
		}
		Voice voice;
		for (std::size_t i = 0; i < voice.sounds.size(); ++i) {
			voice.sounds[i] = le32(bytes, at + kSounds + 4 * i);
		}
		out.insert_or_assign(le32(bytes, at), voice);
	}
	return out;
}

std::expected<std::vector<std::string>, Error> parseBankNames(std::span<const std::byte> bytes) {
	constexpr std::size_t kFirst = 0x14, kBank = 28, kName = 16, kMost = 16;
	const std::size_t count = bytes.size() < kFirst ? kMost + 1 : le32(bytes, 0x10);
	if (count > kMost || !within(kFirst, count * kBank, bytes.size())) {
		return std::unexpected(corrupt("banks of a mission"));
	}
	std::vector<std::string> out;
	for (std::size_t i = 0; i < count; ++i) {
		std::string name;
		for (const std::byte b : bytes.subspan(kFirst + i * kBank, kName)) {
			const char c = std::to_integer<char>(b);
			if (c == 0) {
				break;
			}
			if ((c < 'A' || c > 'Z') && (c < '0' || c > '9') && c != '_') {
				return std::unexpected(corrupt("name of a bank"));
			}
			name.push_back(c);
		}
		out.push_back(std::move(name));
	}
	return out;
}

std::expected<std::vector<std::uint32_t>, Error> parseAmbience(std::span<const std::byte> bytes) {
	// A word, then records of 24 bytes whose first word is the sound; polygons have five bits for the number.
	constexpr std::size_t kFirst = 4, kRecord = 24, kMost = 32;
	if (bytes.size() < kFirst + kRecord) {
		return std::unexpected(corrupt("the ambient palette is too short"));
	}
	std::vector<std::uint32_t> out;
	for (std::size_t at = kFirst; at + kRecord <= bytes.size() && out.size() < kMost; at += kRecord) {
		out.push_back(le32(bytes, at));
	}
	return out;
}

std::expected<Music, Error> parseMusic(std::span<const std::byte> bytes) {
	constexpr std::size_t kOffset = 8, kEntry = 12, kMost = 16;
	const std::size_t at = bytes.size() < kOffset + 4 ? bytes.size() : le32(bytes, kOffset);
	if (!within(at, kEntry, bytes.size())) {
		return std::unexpected(corrupt("music of a mission"));
	}
	const std::size_t calm = le32(bytes, at), fight = le32(bytes, at + 4);
	if (calm > kMost || fight > kMost || !within(at + kEntry, (calm + fight) * kEntry, bytes.size())) {
		return std::unexpected(corrupt("music of a mission"));
	}
	Music out;
	for (std::size_t i = 0; i < calm + fight; ++i) {
		(i < calm ? out.calm : out.fight).push_back(le32(bytes, at + kEntry + i * kEntry));
	}
	return out;
}

std::expected<std::vector<StepSounds>, Error> parseStepSounds(std::span<const std::byte> bytes) {
	constexpr std::size_t kOffsets = 0x28, kMaterial = 92;
	const std::size_t begin = bytes.size() < kOffsets ? bytes.size() : le32(bytes, 0x1C);
	if (begin < kOffsets || begin > bytes.size()) {
		return std::unexpected(corrupt("materials"));
	}
	std::vector<StepSounds> out;
	// The offsets of the records come right before them.
	for (std::size_t at = kOffsets; at + 4 <= begin; at += 4) {
		const std::size_t record = le32(bytes, at);
		if (!within(record, kMaterial, bytes.size())) {
			return std::unexpected(corrupt("a material"));
		}
		// Landing is heard as the jumping one, not the falling one (docs/re/sound-list.md).
		out.push_back({le32(bytes, record + 4), le32(bytes, record + 8), le32(bytes, record + 12), le32(bytes, record + 16)});
	}
	return out;
}

std::expected<std::map<std::uint32_t, std::uint32_t>, Error> parseReloadSounds(std::span<const std::byte> bytes) {
	constexpr std::size_t kList = 0x64, kNamed = 0x190, kParameters = 0x19C, kReload = 0x3C;
	const std::size_t begin = bytes.size() < kList + 8 ? bytes.size() + 1 : le32(bytes, kList), end = begin > bytes.size() ? 0 : le32(bytes, kList + 4);
	if (end < begin || end > bytes.size() || (end - begin) % 4 != 0) {
		return std::unexpected(corrupt("weapons"));
	}
	std::map<std::uint32_t, std::uint32_t> out;
	for (std::size_t at = begin; at < end; at += 4) {
		const std::size_t weapon = le32(bytes, at);
		const std::size_t parameters = within(weapon, kParameters + 4, bytes.size()) ? le32(bytes, weapon + kParameters) : bytes.size();
		if (!within(parameters, kReload + 4, bytes.size())) {
			return std::unexpected(corrupt("a weapon"));
		}
		out.insert_or_assign(le32(bytes, weapon + kNamed), le32(bytes, parameters + kReload));
	}
	return out;
}

}  // namespace socom::formats
