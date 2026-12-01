#pragma once

#include "formats/sound_stream.h"

namespace socom::formats {

// docs/re/films.md. The picture's units and the sound's frames, each one after the other.
struct Film {
	static constexpr std::uint32_t kRateOver = 1001, kRate = 30'000;  // pictures in so many seconds
	std::vector<std::byte> picture;
	std::vector<std::pair<std::size_t, std::size_t>> units;  // of picture: begin and size
	std::vector<std::byte> sound;                            // frames alone
	SoundStream stream{};                                    // of sound, from its start. No frames if there is none
};

[[nodiscard]] std::expected<Film, Error> parseFilm(std::span<const std::byte> bytes);

}  // namespace socom::formats
