#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace socom::disc {

enum class ErrorCode { Io, Corrupt, Unsupported, OutOfRange };

struct Error {
	ErrorCode code;
	std::string message;
};

inline constexpr std::uint32_t kSectorSize = 2048;

// The logical bytes of a disc image, whatever container holds them.
// Not thread-safe: a read moves the file position. Open one per thread.
class Disc {
public:
	Disc() = default;
	Disc(const Disc &) = delete;
	Disc &operator=(const Disc &) = delete;
	virtual ~Disc() = default;

	// Always a multiple of kSectorSize.
	[[nodiscard]] virtual std::uint64_t size() const = 0;

	// Fills out completely or fails. On failure the contents of out are unspecified.
	[[nodiscard]] std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out);

private:
	// offset and out.size() are within size() here.
	virtual std::expected<void, Error> readInRange(std::uint64_t offset, std::span<std::byte> out) = 0;
};

// Opens an ISO or a CSO (version 1), told apart by content rather than by file name.
[[nodiscard]] std::expected<std::unique_ptr<Disc>, Error> openDisc(const std::filesystem::path &path);

}  // namespace socom::disc
