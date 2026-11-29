#include "formats/names.h"

#include <zlib.h>

#include <algorithm>

namespace socom::formats {

namespace {

constexpr std::size_t kLongest = 64;

}  // namespace

std::uint32_t nameHash(std::string_view name) {
	return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(name.data()), name.size()));
}

Names parseNames(std::string_view text) {
	Names names;
	while (!text.empty()) {
		const std::size_t end = std::min(text.find('\n'), text.size());
		std::string_view line = text.substr(0, end);
		text.remove_prefix(std::min(end + 1, text.size()));
		if (line.ends_with('\r')) {
			line.remove_suffix(1);
		}
		if (line.empty() || line.size() > kLongest || !std::ranges::all_of(line, [](char c) { return c > ' ' && c < '\x7f'; })) {
			continue;
		}
		names.try_emplace(nameHash(line), line);
	}
	return names;
}

}  // namespace socom::formats
