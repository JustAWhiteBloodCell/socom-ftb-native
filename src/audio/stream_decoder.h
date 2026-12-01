#pragma once

#include <memory>

#include "formats/sound_stream.h"

namespace socom::audio {

// Decodes frames of a stream. Only where libavcodec is built in (SOCOM_LIBAVCODEC); elsewhere there is none to create.
class StreamDecoder {
public:
	[[nodiscard]] static std::expected<std::unique_ptr<StreamDecoder>, formats::Error> create(const formats::SoundStream &stream);
	StreamDecoder() = default;
	StreamDecoder(const StreamDecoder &) = delete;
	StreamDecoder &operator=(const StreamDecoder &) = delete;
	virtual ~StreamDecoder() = default;

	// One frame to at most kFrameSamples pairs of left and right, appended to out. A frame that cannot be decoded is an error, and the next may be.
	[[nodiscard]] virtual std::expected<void, formats::Error> decode(std::span<const std::byte> frame, std::vector<float> &out) = 0;
};

}  // namespace socom::audio
