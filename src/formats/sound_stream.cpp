#include "formats/sound_stream.h"

#include <algorithm>
#include <array>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::uint32_t kRiff = 0x46464952, kWave = 0x45564157, kFormat = 0x20746D66, kFact = 0x74636166, kSampler = 0x6C706D73, kData = 0x61746164;
// What the format calls itself, the first four bytes.
constexpr std::uint32_t kAtrac3Plus = 0xE923AABF;
constexpr std::size_t kMostChunks = 16;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "stream: " + what}; }
Error unsupported(const std::string &what) { return Error{ErrorCode::Unsupported, "stream: " + what}; }

}  // namespace

std::expected<SoundStream, Error> parseSoundStream(Source &source, std::uint64_t offset, std::uint64_t size) {
	if (offset > source.size() || size > source.size() - offset) {
		return std::unexpected(corrupt("outside its source"));
	}
	// Up to 64 bytes of a chunk, which is all that is needed of any.
	std::array<std::byte, 64> bytes{};
	const auto read = [&](std::uint64_t at, std::size_t count) -> std::expected<std::span<const std::byte>, Error> {
		if (at > size || count > size - at) {
			return std::unexpected(corrupt("a chunk is cut off"));
		}
		const auto part = std::span(bytes).first(count);
		if (auto done = source.read(offset + at, part); !done) {
			return std::unexpected(done.error());
		}
		return std::span<const std::byte>(part);
	};
	if (const auto head = read(0, 12); !head) {
		return std::unexpected(head.error());
	} else if (le32(*head, 0) != kRiff || le32(*head, 8) != kWave) {
		return std::unexpected(unsupported("not a RIFF file"));
	}
	SoundStream out;
	std::optional<std::pair<std::uint32_t, std::uint32_t>> loop;
	std::uint64_t at = 12;
	for (std::size_t chunk = 0; chunk < kMostChunks; ++chunk) {
		const auto head = read(at, 8);
		if (!head) {
			return std::unexpected(head.error());
		}
		const std::uint32_t kind = le32(*head, 0);
		const std::uint64_t length = le32(*head, 4);
		at += 8;
		const auto body = read(at, kind == kData ? 0 : static_cast<std::size_t>(std::min<std::uint64_t>(length, bytes.size())));
		if (!body) {
			return std::unexpected(body.error());
		}
		if (kind == kFormat) {
			if (body->size() < 0x34 || (le32(*body, 0) & 0xFFFF) != 0xFFFE || le32(*body, 0x18) != kAtrac3Plus) {
				return std::unexpected(unsupported("not ATRAC3plus"));
			}
			out.channels = le32(*body, 0) >> 16;
			out.rate = le32(*body, 4);
			out.frameSize = le32(*body, 12) & 0xFFFF;
			if (out.channels < 1 || out.channels > 2 || out.rate != 44'100 || out.frameSize < 8 || out.frameSize > 8192) {
				return std::unexpected(unsupported("channels, rate or frames"));
			}
		} else if (kind == kFact && body->size() >= 8) {
			out.skipped = le32(*body, 4);
		} else if (kind == kSampler && body->size() >= 0x34 && le32(*body, 0x1C) > 0) {
			loop = std::pair{le32(*body, 0x2C), le32(*body, 0x30)};
		} else if (kind == kData) {
			if (out.frameSize == 0) {
				return std::unexpected(corrupt("no format before its data"));
			}
			if (length > size - at) {
				return std::unexpected(corrupt("its data is cut off"));
			}
			out.dataAt = offset + at;
			out.frames = length / out.frameSize;
			if (out.frames == 0) {
				return std::unexpected(corrupt("no frames"));
			}
			out.skipped = std::min(out.skipped, 4 * SoundStream::kFrameSamples);
			// In samples of the file's, the last one too. A loop is kept in whole frames.
			if (loop) {
				const std::uint64_t begin = loop->first / SoundStream::kFrameSamples;
				const std::uint64_t end = std::min<std::uint64_t>(out.frames, loop->second / SoundStream::kFrameSamples + 1);
				if (begin < end) {
					out.loop = SoundStream::Loop{begin, end};
				}
			}
			return out;
		}
		at += length + length % 2;
		if (at > size) {
			return std::unexpected(corrupt("a chunk is cut off"));
		}
	}
	return std::unexpected(corrupt("too many chunks"));
}

}  // namespace socom::formats
