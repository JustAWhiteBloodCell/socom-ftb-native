#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace socom::cache {

struct ConverterId {
	std::string_view name;
	// Bump on any change to the converter's output: that is the whole invalidation mechanism.
	std::uint32_t version;
};

// Identifies one converted asset. sourceHash is a content hash of the logical file on the disc, so an
// ISO and a CSO of the same disc share entries.
struct CacheKey {
	std::string_view sourceHash;
	ConverterId converter;
	std::string_view options;

	// Injective: each field is length-prefixed, so no two different keys give the same text.
	[[nodiscard]] std::string canonical() const;
};

}  // namespace socom::cache
