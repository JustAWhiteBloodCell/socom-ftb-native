#pragma once

#include <optional>

#include "formats/source.h"

namespace socom::formats {

// A RIFF file in ATRAC3plus, docs/re/sound-list.md. Frames are all of one size, and 2048 samples a channel.
struct SoundStream {
	static constexpr std::uint32_t kFrameSamples = 2048;
	struct Loop {
		std::uint64_t begin = 0, end = 0;  // frames, the end behind the last
	};

	std::uint32_t channels = 0;  // 1 or 2
	std::uint32_t rate = 0;
	std::uint32_t frameSize = 0;
	std::uint64_t dataAt = 0;  // from the start of the source
	std::uint64_t frames = 0;
	std::uint32_t skipped = 0;  // samples at the start that are not heard
	std::optional<Loop> loop;
};

// Reads the headers of the part of a source from offset on.
[[nodiscard]] std::expected<SoundStream, Error> parseSoundStream(Source &source, std::uint64_t offset, std::uint64_t size);

}  // namespace socom::formats
