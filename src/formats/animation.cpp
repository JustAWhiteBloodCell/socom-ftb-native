#include "formats/animation.h"

#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x18;
constexpr std::size_t kClip = 0x60;
constexpr std::size_t kTrack = 16;
constexpr float kPositionUnit = 1.0f / 256;
constexpr float kRotationUnit = 1.0f / 32767;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "animation: " + what}; }

bool isList(std::span<const std::byte> entry, std::size_t begin, std::size_t end, std::size_t size) {
	return begin <= end && end <= entry.size() && (end - begin) % size == 0;
}

// Reads count values in groups of N.
template <std::size_t N>
std::expected<std::vector<std::array<float, N>>, Error> readKeys(std::span<const std::byte> entry, std::size_t at, std::size_t count,
																 std::size_t frames, float unit) {
	if (count != N && count != N * frames) {
		return std::unexpected(corrupt("key count"));
	}
	if (at > entry.size() || 2 * count > entry.size() - at) {
		return std::unexpected(corrupt("keys outside the entry"));
	}
	std::vector<std::array<float, N>> out(count / N);
	for (std::size_t i = 0; i < count; ++i) {
		const std::uint32_t raw = std::to_integer<std::uint32_t>(entry[at + 2 * i]) | std::to_integer<std::uint32_t>(entry[at + 2 * i + 1]) << 8;
		out[i / N][i % N] = static_cast<float>(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(raw))) * unit;
	}
	return out;
}

}  // namespace

std::expected<std::vector<Clip>, Error> parseAnimations(std::span<const std::byte> entry) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t begin = le32(entry, 0x10), end = le32(entry, 0x14);
	if (!isList(entry, begin, end, kClip)) {
		return std::unexpected(corrupt("clip list"));
	}
	std::vector<Clip> clips;
	for (std::size_t at = begin; at < end; at += kClip) {
		Clip clip;
		clip.hash = le32(entry, at + 0x24);
		clip.number = le32(entry, at + 0x58) & 0x3FF;
		clip.frames = le32(entry, at + 0x20) & 0xFF;
		clip.seconds = std::bit_cast<float>(le32(entry, at + 0x2C));
		const std::size_t first = le32(entry, at), last = le32(entry, at + 4);
		if (!isList(entry, first, last, kTrack) || (last - first) / kTrack != (le32(entry, at + 0x20) >> 16 & 0xFF)) {
			return std::unexpected(corrupt("track list"));
		}
		if (clip.frames == 0 && first == last && clip.seconds == 0) {
			continue;  // A name without an animation.
		}
		if (clip.frames == 0 || !std::isfinite(clip.seconds) || clip.seconds <= 0) {
			return std::unexpected(corrupt("clip length"));
		}
		for (std::size_t track = first; track < last; track += kTrack) {
			const std::uint32_t counts = le32(entry, track + 12);
			auto positions = readKeys<3>(entry, le32(entry, track + 4), counts & 0xFFFF, clip.frames, kPositionUnit);
			auto rotations = readKeys<4>(entry, le32(entry, track + 8), counts >> 16, clip.frames, kRotationUnit);
			if (!positions || !rotations) {
				return std::unexpected(!positions ? positions.error() : rotations.error());
			}
			clip.tracks.push_back({le32(entry, track), std::move(*positions), std::move(*rotations)});
		}
		clips.push_back(std::move(clip));
	}
	return clips;
}

}  // namespace socom::formats
