#include "formats/film.h"

#include <algorithm>
#include <array>

namespace socom::formats {

namespace {

constexpr std::array<std::byte, 5> kUnit{std::byte{0}, std::byte{0}, std::byte{0}, std::byte{1}, std::byte{9}};

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "film: " + what}; }
Error unsupported(const std::string &what) { return Error{ErrorCode::Unsupported, "film: " + what}; }

// Big-endian. The caller has checked that they are inside.
std::uint32_t number(std::span<const std::byte> bytes, std::size_t at, std::size_t size) {
	std::uint32_t out = 0;
	for (std::size_t i = 0; i < size; ++i) {
		out = (out << 8) | std::to_integer<std::uint32_t>(bytes[at + i]);
	}
	return out;
}

// Splits the picture at its marks.
std::expected<void, Error> split(Film &film) {
	constexpr std::size_t kMostUnits = 200'000;
	auto at = film.picture.begin();
	if (!std::ranges::equal(std::span(film.picture).first(std::min(kUnit.size(), film.picture.size())), kUnit)) {
		return std::unexpected(corrupt("its picture has no beginning"));
	}
	while (at != film.picture.end()) {
		const auto next = std::search(at + 1, film.picture.end(), kUnit.begin(), kUnit.end());
		if (film.units.size() == kMostUnits) {
			return std::unexpected(corrupt("too many pictures"));
		}
		film.units.emplace_back(static_cast<std::size_t>(at - film.picture.begin()), static_cast<std::size_t>(next - at));
		at = next;
	}
	return {};
}

// Takes what is before each frame of the sound away.
std::expected<void, Error> unframe(Film &film) {
	constexpr std::size_t kHead = 8;
	constexpr std::uint32_t kMark = 0x0FD0;
	std::vector<std::byte> frames;
	for (std::size_t at = 0; at < film.sound.size();) {
		if (film.sound.size() - at < kHead || number(film.sound, at, 2) != kMark) {
			return std::unexpected(corrupt("a frame of sound"));
		}
		const std::uint32_t code = number(film.sound, at + 2, 2);
		const std::uint32_t channels = code >> 10 & 7, size = ((code & 0x3FF) + 1) * 8;
		at += kHead;
		if (size > film.sound.size() - at) {
			return std::unexpected(corrupt("a frame of sound is cut off"));
		}
		if (channels != 2 || (film.stream.frameSize != 0 && film.stream.frameSize != size)) {
			return std::unexpected(unsupported("sound of other channels or frames that differ"));
		}
		film.stream.frameSize = size;
		frames.insert(frames.end(), film.sound.begin() + static_cast<std::ptrdiff_t>(at), film.sound.begin() + static_cast<std::ptrdiff_t>(at + size));
		++film.stream.frames;
		at += size;
	}
	film.sound = std::move(frames);
	film.stream.channels = 2;
	film.stream.rate = 44'100;
	return {};
}

}  // namespace

std::expected<Film, Error> parseFilm(std::span<const std::byte> bytes) {
	constexpr std::uint32_t kPsmf = 0x50534D46, kPack = 0x1BA, kEnd = 0x1B9, kSystem = 0x1BB, kPadding = 0x1BE, kOther = 0x1BF, kPicture = 0x1E0, kSound = 0x1BD;
	constexpr std::size_t kPackHead = 14, kPacketHead = 9, kSubstream = 4;
	if (bytes.size() < 16) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	if (number(bytes, 0, 4) != kPsmf) {
		return std::unexpected(unsupported("not a PSMF file"));
	}
	std::size_t at = number(bytes, 8, 4);
	if (at < 16 || at > bytes.size() || number(bytes, 12, 4) != bytes.size() - at) {
		return std::unexpected(corrupt("not as long as it says"));
	}
	Film film;
	while (at < bytes.size()) {
		if (bytes.size() - at < 4) {
			return std::unexpected(corrupt("a packet is cut off"));
		}
		const std::uint32_t code = number(bytes, at, 4);
		if (code == kEnd) {
			break;
		}
		if (code == kPack) {
			if (bytes.size() - at < kPackHead) {
				return std::unexpected(corrupt("a pack is cut off"));
			}
			at += kPackHead + (std::to_integer<std::size_t>(bytes[at + 13]) & 7);
			if (at > bytes.size()) {
				return std::unexpected(corrupt("a pack is cut off"));
			}
			continue;
		}
		if (code != kSystem && code != kPadding && code != kOther && code != kPicture && code != kSound) {
			return std::unexpected(unsupported("a packet of a kind that is not known"));
		}
		if (bytes.size() - at < 6) {
			return std::unexpected(corrupt("a packet is cut off"));
		}
		const std::size_t length = number(bytes, at + 4, 2), end = at + 6 + length;
		if (length > bytes.size() - at - 6) {
			return std::unexpected(corrupt("a packet is cut off"));
		}
		if (code == kPicture || code == kSound) {
			if (end - at < kPacketHead) {
				return std::unexpected(corrupt("a packet's header"));
			}
			const std::size_t body = at + kPacketHead + std::to_integer<std::size_t>(bytes[at + 8]) + (code == kSound ? kSubstream : 0);
			if (body > end) {
				return std::unexpected(corrupt("a packet's header"));
			}
			// Of several streams of sound only the first is taken.
			if (code == kPicture || std::to_integer<int>(bytes[body - kSubstream]) == 0) {
				auto &out = code == kPicture ? film.picture : film.sound;
				out.insert(out.end(), bytes.begin() + static_cast<std::ptrdiff_t>(body), bytes.begin() + static_cast<std::ptrdiff_t>(end));
			}
		}
		at = end;
	}
	if (auto done = split(film); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = unframe(film); !done) {
		return std::unexpected(done.error());
	}
	return film;
}

}  // namespace socom::formats
