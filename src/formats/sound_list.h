#pragma once

#include <map>

#include "formats/source.h"

namespace socom::formats {

// docs/re/sound-list.md. Names are hashes, see names.h.
struct ListedSound {
	enum class Kind : std::uint8_t { Bank, Stream, Choice, Other };
	// Which of the options' volumes counts.
	enum class Part : std::uint8_t { Effects, Music, Speech };
	Kind kind = Kind::Other;
	Part part = Part::Effects;
	std::uint32_t file = 0;              // of a stream: the hash of its name in an archive
	std::vector<std::uint32_t> choices;  // of a choice: the names of others, all as likely
};

using SoundList = std::map<std::uint32_t, ListedSound>;

// Parses a ZSND entry.
[[nodiscard]] std::expected<SoundList, Error> parseSoundList(std::span<const std::byte> bytes);

}  // namespace socom::formats
