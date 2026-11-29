#pragma once

#include "cache/store.h"
#include "formats/texture.h"

namespace socom::convert {

using disc::Error;

// Bump on any change to the bytes convertTexture returns.
inline constexpr cache::ConverterId kTextureConverter{"texture-rgba", 2};

struct Picture {
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::vector<std::uint8_t> rgba;
	bool operator==(const Picture &) const = default;
};

// Decodes a texture record, or takes it from the cache. The key is the record's content, so the same
// record in another file, or the same disc in another container, is the same entry.
[[nodiscard]] std::expected<Picture, Error> convertTexture(cache::Store &store, std::span<const std::byte> record);

}  // namespace socom::convert
