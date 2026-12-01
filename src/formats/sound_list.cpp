#include "formats/sound_list.h"

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x60, kSettings = 20, kRecord = 32, kChoice = 0x44;
// The first words of the kinds. They differ from build to build, so another disc's list is refused.
constexpr std::uint32_t kBank = 0x912A28, kStream = 0x913148, kStreamToo = 0x9130A0, kChoiceOf = 0x913840, kTimed = 0x9133D8, kVoices = 0x9135F0;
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
		switch (le32(bytes, at)) {
		case kBank: sound.kind = ListedSound::Kind::Bank; break;
		case kStream:
		case kStreamToo: {
			sound.kind = ListedSound::Kind::Stream;
			sound.file = le32(bytes, at + 8);
			const unsigned family = std::to_integer<unsigned>(bytes[own + 9]);
			sound.part = family == 0x20 || family == 0x60 ? ListedSound::Part::Music : ListedSound::Part::Speech;
			break;
		}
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
		case kTimed:
		case kVoices: break;
		default: return std::unexpected(Error{ErrorCode::Unsupported, "list of sounds: a kind that is not known"});
		}
		out.insert_or_assign(le32(bytes, at + 4), std::move(sound));
	}
	return out;
}

}  // namespace socom::formats
