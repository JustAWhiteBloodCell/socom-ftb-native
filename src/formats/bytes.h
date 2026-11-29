#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace socom::formats {

// The caller has checked that at + 4 is inside bytes.
[[nodiscard]] inline std::uint32_t le32(std::span<const std::byte> bytes, std::size_t at) {
	std::uint32_t value = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		value |= std::to_integer<std::uint32_t>(bytes[at + i]) << (8 * i);
	}
	return value;
}

}  // namespace socom::formats
