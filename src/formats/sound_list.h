#pragma once

#include <array>
#include <map>
#include <string_view>

#include "formats/source.h"

namespace socom::formats {

// docs/re/sound-list.md. Names are hashes, see names.h.
struct ListedSound {
	enum class Kind : std::uint8_t { Bank, Stream, Choice, Sequence };
	// Which of the options' volumes counts.
	enum class Part : std::uint8_t { Effects, Music, Speech };
	Kind kind = Kind::Bank;
	Part part = Part::Effects;
	std::uint32_t file = 0;              // of a stream: the hash of its name in an archive
	std::vector<std::uint32_t> choices;  // of a choice: the names of others, all as likely
	// Of a sequence, one after the other: a sound by its name, or 0 and how many seconds of silence.
	struct Step {
		std::uint32_t name = 0;
		float wait = 0;
		bool operator==(const Step &) const = default;
	};
	std::vector<Step> steps;
	std::uint32_t text = 0;  // of a stream: the hash of what is said in it, or 0
	float shown = 0;         // and how many seconds that is seen
	float near = 0, far = 0;             // as loud as it is up to there, and not heard from there on
};

using SoundList = std::map<std::uint32_t, ListedSound>;

// Parses a ZSND entry of Fireteam Bravo 2, whose sounds' settings are in a table of their own.
[[nodiscard]] std::expected<SoundList, Error> parseSoundList(std::span<const std::byte> bytes);
// Of Fireteam Bravo 1, whose sounds each hold their settings (docs/re/sound-list.md, "Fireteam Bravo 1").
[[nodiscard]] std::expected<SoundList, Error> parseSoundListInline(std::span<const std::byte> bytes);

// A game's list of sounds, which its profile hands over (readers.h). Another game's list is an error that names it.
class SoundListReader {
public:
	virtual ~SoundListReader() = default;
	[[nodiscard]] virtual std::expected<SoundList, Error> list(std::span<const std::byte> entry) const = 0;
	// Such as "sounds-table", for messages.
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

class SoundListTable final : public SoundListReader {
public:
	[[nodiscard]] std::expected<SoundList, Error> list(std::span<const std::byte> entry) const override { return parseSoundList(entry); }
	[[nodiscard]] std::string_view layout() const override { return "sounds-table"; }
};

class SoundListInline final : public SoundListReader {
public:
	[[nodiscard]] std::expected<SoundList, Error> list(std::span<const std::byte> entry) const override { return parseSoundListInline(entry); }
	[[nodiscard]] std::string_view layout() const override { return "sounds-inline"; }
};

// Of a ZSND entry: the sounds of each bank by their places, for banks that have no names. Banks and sounds are hashes of names.
using BankSounds = std::map<std::uint32_t, std::map<std::uint32_t, std::uint32_t>>;
[[nodiscard]] std::expected<BankSounds, Error> parseBankSounds(std::span<const std::byte> bytes);

// Of a CHAR entry: what its characters say, by their names.
struct Voice {
	// What happens, by its place. Not all of them are known.
	static constexpr std::size_t kTargetDown = 14, kSighted = 16, kReplyMove = 12, kReply = 40, kArrived = 71, kRestrained = 63, kHealed = 75, kHurt = 44, kDeath = 46, kContact = 49, kFires = 52, kHears = 57, kCalm = 78;
	std::array<std::uint32_t, 86> sounds{};
	[[nodiscard]] std::uint32_t death() const { return sounds[kDeath]; }
};
[[nodiscard]] std::expected<std::map<std::uint32_t, Voice>, Error> parseVoices(std::span<const std::byte> bytes);

// Parses a BANK entry: the names of the banks of sounds that a mission has.
[[nodiscard]] std::expected<std::vector<std::string>, Error> parseBankNames(std::span<const std::byte> bytes);

// The music of a mission, by the names of sequences: where nothing happens, and in a fight.
struct Music {
	std::vector<std::uint32_t> calm, fight;
	bool operator==(const Music &) const = default;
};
// Of a BANK entry.
[[nodiscard]] std::expected<Music, Error> parseMusic(std::span<const std::byte> bytes);

// Of the APAL entry of GLOBAL.ZDB: the loop of each record of the ambient palette by its number, as polygons of levels name it, 0 for none.
// docs/re/sound-list.md
[[nodiscard]] std::expected<std::vector<std::uint32_t>, Error> parseAmbience(std::span<const std::byte> bytes);

// What is heard on a material, by its place in a MATL entry. 0: nothing.
struct StepSounds {
	std::uint32_t run = 0, sneak = 0, crawl = 0, land = 0;
};
[[nodiscard]] std::expected<std::vector<StepSounds>, Error> parseStepSounds(std::span<const std::byte> bytes);

// Of a WEAP entry: what reloading a weapon sounds like, by its name.
[[nodiscard]] std::expected<std::map<std::uint32_t, std::uint32_t>, Error> parseReloadSounds(std::span<const std::byte> bytes);

}  // namespace socom::formats
