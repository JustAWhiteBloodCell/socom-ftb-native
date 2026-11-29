#pragma once

#include <array>

#include "formats/source.h"

namespace socom::formats {

// docs/re/zdb.md
struct ZdbEntry {
	std::string name;
	std::array<char, 4> type{};
	std::uint32_t typeValue = 0;  // word 44, meaning unknown
	std::uint64_t offset = 0;     // from the start of the file
	std::uint32_t size = 0;
	std::uint32_t crc = 0;
	bool dependency = false;  // a DEP_ entry: only its name means anything

	[[nodiscard]] std::string_view typeName() const { return {type.data(), type.size()}; }
};

// Keeps no data: entries are loaded one at a time. The source must outlive it.
class Zdb {
public:
	[[nodiscard]] static std::expected<Zdb, Error> open(Source &source);

	[[nodiscard]] const std::vector<ZdbEntry> &entries() const { return entries_; }  // in file order

	// Reads an entry's data and checks its CRC.
	[[nodiscard]] std::expected<std::vector<std::byte>, Error> load(const ZdbEntry &entry) const;

private:
	explicit Zdb(Source &source) : source_(&source) {}

	Source *source_;
	std::vector<ZdbEntry> entries_;
};

}  // namespace socom::formats
