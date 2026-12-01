#include "film/picture_decoder.h"

namespace socom::film {

std::expected<std::unique_ptr<PictureDecoder>, Error> PictureDecoder::create() {
	return std::unexpected(Error{formats::ErrorCode::Unsupported, "built without libavcodec (SOCOM_LIBAVCODEC), so there are no films"});
}

}  // namespace socom::film
