#pragma once

#include <memory>

#include "formats/film.h"

namespace socom::film {

using formats::Error;

struct Picture {
	std::uint32_t width = 0, height = 0;
	std::vector<std::uint8_t> rgba;
};

// Decodes units of a film's picture. Only where libavcodec is built in (SOCOM_LIBAVCODEC); elsewhere there is none to create.
class PictureDecoder {
public:
	[[nodiscard]] static std::expected<std::unique_ptr<PictureDecoder>, Error> create();
	PictureDecoder() = default;
	PictureDecoder(const PictureDecoder &) = delete;
	PictureDecoder &operator=(const PictureDecoder &) = delete;
	virtual ~PictureDecoder() = default;

	// One unit; nothing after the last, for what is still inside. Pictures come out in the order they are shown, some units late.
	[[nodiscard]] virtual std::expected<void, Error> send(std::span<const std::byte> unit) = 0;
	// The next picture that has come out, if there is one. wanted: otherwise it is only passed by.
	[[nodiscard]] virtual std::expected<bool, Error> receive(Picture &out, bool wanted) = 0;
};

}  // namespace socom::film
