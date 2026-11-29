#pragma once

#include <array>
#include <bit>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "disc/disc.h"
#include "formats/bytes.h"

// What scene nodes have in common (docs/re/levels.md). Offsets are from the start of the entry.
namespace socom::formats::node {

inline constexpr std::size_t kSize = 0xD4;  // as much as is read of one
inline constexpr std::size_t kHash = 0x04;
inline constexpr std::size_t kMatrix = 0x10;
inline constexpr std::size_t kChildren = 0x50;
inline constexpr std::size_t kMeshes = 0x9C;

using Matrix = std::array<float, 16>;
inline constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

inline bool fits(std::span<const std::byte> bytes, std::size_t at, std::size_t size) {
	return at <= bytes.size() && size <= bytes.size() - at;
}

inline Matrix readMatrix(std::span<const std::byte> bytes, std::size_t at) {
	Matrix out{};
	for (std::size_t i = 0; i < out.size(); ++i) {
		out[i] = std::bit_cast<float>(le32(bytes, at + 4 * i));
	}
	return out;
}

// The last column of every matrix on the disc.
inline bool isPlacement(const Matrix &m) { return m[3] == 0 && m[7] == 0 && m[11] == 0 && m[15] == 1; }

// First a, then b.
inline Matrix multiply(const Matrix &a, const Matrix &b) {
	Matrix out{};
	for (std::size_t row = 0; row < 4; ++row) {
		for (std::size_t column = 0; column < 4; ++column) {
			for (std::size_t k = 0; k < 4; ++k) {
				out[4 * row + column] += a[4 * row + k] * b[4 * k + column];
			}
		}
	}
	return out;
}

// A list of offsets, whose begin and end are stored at `at`, which must fit.
[[nodiscard]] inline std::expected<std::vector<std::size_t>, disc::Error> readList(std::span<const std::byte> entry, std::size_t at) {
	const std::size_t begin = le32(entry, at), end = le32(entry, at + 4);
	if (begin > end || end > entry.size() || (end - begin) % 4 != 0) {
		return std::unexpected(disc::Error{disc::ErrorCode::Corrupt, "node: list of a node"});
	}
	std::vector<std::size_t> out;
	for (std::size_t i = begin; i < end; i += 4) {
		out.push_back(le32(entry, i));
	}
	return out;
}

}  // namespace socom::formats::node
