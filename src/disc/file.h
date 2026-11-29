#pragma once

#include <fstream>

#include "disc/disc.h"

namespace socom::disc {

// Random-access reads from a host file.
class File {
public:
	[[nodiscard]] static std::expected<File, Error> open(const std::filesystem::path &path);

	[[nodiscard]] std::uint64_t size() const { return size_; }
	[[nodiscard]] std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out);

private:
	std::ifstream stream_;
	std::uint64_t size_ = 0;
};

}  // namespace socom::disc
