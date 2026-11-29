#include "platform/window.h"

namespace socom::platform {

Rect letterbox(Extent outer) {
	const std::uint64_t shapeWidth = render::kPspScreen.width, shapeHeight = render::kPspScreen.height;
	std::uint64_t width = outer.width;
	std::uint64_t height = width * shapeHeight / shapeWidth;
	if (height > outer.height) {
		height = outer.height;
		width = height * shapeWidth / shapeHeight;
	}
	return {static_cast<std::int32_t>((outer.width - width) / 2), static_cast<std::int32_t>((outer.height - height) / 2),
			static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)};
}

}  // namespace socom::platform
