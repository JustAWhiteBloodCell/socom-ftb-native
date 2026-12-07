#include "formats/animation.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <map>
#include <string>
#include <string_view>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x18;
constexpr std::size_t kClip = 0x60;
constexpr std::size_t kTrack = 16;
constexpr std::size_t kBlend = 64;
constexpr std::size_t kParts = 3;
constexpr std::size_t kShare = 2;  // FTB2 uses less than its entries have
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

// A name without an animation of its own.
bool isEmpty(std::span<const std::byte> entry, std::size_t at) {
	return (le32(entry, at + 0x20) & 0xFF) == 0 && le32(entry, at) == le32(entry, at + 4) && std::bit_cast<float>(le32(entry, at + 0x2C)) == 0;
}

// The clip is in the entry and not empty. budget is how many more bytes of tracks and keys the clips may have: hostile
// clips could share theirs, and so ask for far more memory than the entry has.
std::expected<Clip, Error> readClip(std::span<const std::byte> entry, std::size_t at, std::size_t &budget) {
	Clip clip;
	clip.hash = le32(entry, at + 0x24);
	clip.number = le32(entry, at + 0x58) & 0x3FF;
	clip.frames = le32(entry, at + 0x20) & 0xFF;
	clip.seconds = std::bit_cast<float>(le32(entry, at + 0x2C));
	clip.distance = std::bit_cast<float>(le32(entry, at + 0x34));
	clip.fade = std::bit_cast<float>(le32(entry, at + 0x3C));
	clip.repeats = (le32(entry, at + 0x58) >> 20 & 1) != 0;
	const std::size_t first = le32(entry, at), last = le32(entry, at + 4);
	if (!isList(entry, first, last, kTrack) || (last - first) / kTrack != (le32(entry, at + 0x20) >> 16 & 0xFF)) {
		return std::unexpected(corrupt("track list"));
	}
	if (clip.frames == 0 || !std::isfinite(clip.seconds) || clip.seconds <= 0) {
		return std::unexpected(corrupt("clip length"));
	}
	if (!std::isfinite(clip.distance) || clip.distance < 0) {
		return std::unexpected(corrupt("clip distance"));
	}
	if (!std::isfinite(clip.fade) || clip.fade < 0) {
		return std::unexpected(corrupt("clip fade"));
	}
	for (std::size_t track = first; track < last; track += kTrack) {
		const std::uint32_t counts = le32(entry, track + 12);
		const std::size_t cost = kTrack + 2 * ((counts & 0xFFFF) + (counts >> 16));
		if (cost > budget) {
			return std::unexpected(corrupt("tracks shared by clips"));
		}
		budget -= cost;
		auto positions = readKeys<3>(entry, le32(entry, track + 4), counts & 0xFFFF, clip.frames, kPositionUnit);
		auto rotations = readKeys<4>(entry, le32(entry, track + 8), counts >> 16, clip.frames, kRotationUnit);
		if (!positions || !rotations) {
			return std::unexpected(!positions ? positions.error() : rotations.error());
		}
		clip.tracks.push_back({le32(entry, track), std::move(*positions), std::move(*rotations)});
	}
	return clip;
}

}  // namespace

std::vector<std::string> boundClipFiles(std::span<const std::string> files) {
	std::vector<std::string> out;
	for (const std::string_view name : {"aux_gzan.zdb", "aux_szan.zdb"}) {
		const auto found = std::ranges::find_if(files, [name](const std::string &path) {
			const std::string_view base = std::string_view(path).substr(path.find_last_of('/') + 1);
			return std::ranges::equal(base, name, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
		});
		if (found != files.end()) {
			out.push_back(*found);
		}
	}
	return out;
}

std::optional<std::size_t> clipOf(const Animations &animations, std::uint32_t number) {
	const auto &all = animations.clips;
	const auto found = std::ranges::find_last_if(all, [number](const Clip &c) { return c.number == number && !c.ofBlend; });
	return found.empty() ? std::nullopt : std::optional(static_cast<std::size_t>(found.begin() - all.begin()));
}

std::expected<Animations, Error> parseAnimations(std::span<const std::byte> entry) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t begin = le32(entry, 0x10), end = le32(entry, 0x14);
	if (!isList(entry, begin, end, kClip)) {
		return std::unexpected(corrupt("clip list"));
	}
	Animations out;
	std::size_t budget = kShare * entry.size();
	std::map<std::size_t, std::size_t> places;  // of clips of blends, by offset
	for (std::size_t at = begin; at < end; at += kClip) {
		if (!isEmpty(entry, at)) {
			auto clip = readClip(entry, at, budget);
			if (!clip) {
				return std::unexpected(clip.error());
			}
			out.clips.push_back(std::move(*clip));
		} else if (const std::size_t record = le32(entry, at + 0x1C); record != 0) {
			Blend blend{le32(entry, at + 0x24), le32(entry, at + 0x58) & 0x3FF, {}};
			if (record > entry.size() || kBlend > entry.size() - record) {
				return std::unexpected(corrupt("blend outside the entry"));
			}
			const std::size_t count = le32(entry, record + 4);
			if (count < 1 || count > kParts) {
				return std::unexpected(corrupt("number of clips of a blend"));
			}
			for (std::size_t i = 0; i < count; ++i) {
				const std::size_t part = record + 16 + 12 * i, clipAt = le32(entry, part);
				const float lowest = std::bit_cast<float>(le32(entry, part + 4)), highest = std::bit_cast<float>(le32(entry, part + 8));
				const bool first = blend.parts.empty();
				if (!std::isfinite(lowest) || !std::isfinite(highest) || lowest >= highest ||
					(!first && (lowest < blend.parts.back().lowest || lowest > blend.parts.back().highest || highest < blend.parts.back().highest))) {
					return std::unexpected(corrupt("speeds of a blend"));
				}
				if (clipAt > entry.size() || kClip > entry.size() - clipAt || isEmpty(entry, clipAt)) {
					return std::unexpected(corrupt("clip of a blend"));
				}
				const auto [place, isNew] = places.try_emplace(clipAt, out.clips.size());
				if (isNew) {
					auto clip = readClip(entry, clipAt, budget);
					if (!clip) {
						return std::unexpected(clip.error());
					}
					clip->ofBlend = true;
					out.clips.push_back(std::move(*clip));
				}
				blend.parts.push_back({place->second, lowest, highest});
			}
			out.blends.push_back(std::move(blend));
		}
	}
	return out;
}

}  // namespace socom::formats
