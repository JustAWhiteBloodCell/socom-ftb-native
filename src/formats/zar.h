#pragma once

#include "formats/source.h"

namespace socom::formats {

// docs/re/zar.md
struct ZarEntry {
	std::string name;
	std::uint64_t offset = 0;  // from the start of the file
	std::uint32_t size = 0;
};

// Keeps no data: read it through the source, in pieces for large entries. The format has no checksum.
class Zar {
public:
	[[nodiscard]] static std::expected<Zar, Error> open(Source &source);

	[[nodiscard]] const std::vector<ZarEntry> &entries() const { return entries_; }  // without the root

private:
	std::vector<ZarEntry> entries_;
};

}  // namespace socom::formats
