#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "formats/source.h"

namespace socom::formats {

// docs/re/ui-text.md: the texts of menus and missions, by the CRC-32 of a key name. UTF-8 as a rule, but not checked.
class Texts {
public:
	// Parses a LOCZ entry.
	[[nodiscard]] static std::expected<Texts, Error> parse(std::span<const std::byte> entry);

	[[nodiscard]] std::optional<std::string_view> find(std::uint32_t hash) const;
	[[nodiscard]] std::size_t size() const { return rows_.size(); }

private:
	struct Row {
		std::uint32_t hash = 0;
		std::size_t offset = 0;  // in bytes_, where each text ends in 0
	};
	std::vector<Row> rows_;  // by hash
	std::vector<char> bytes_;
};

}  // namespace socom::formats
