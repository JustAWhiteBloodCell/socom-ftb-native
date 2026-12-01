#include "audio/stream_decoder.h"

namespace socom::audio {

std::expected<std::unique_ptr<StreamDecoder>, formats::Error> StreamDecoder::create(const formats::SoundStream &) {
	return std::unexpected(formats::Error{formats::ErrorCode::Unsupported, "built without libavcodec (SOCOM_LIBAVCODEC), so there is no music or speech"});
}

}  // namespace socom::audio
