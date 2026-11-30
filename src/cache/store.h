#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "cache/cache_key.h"

namespace socom::cache {

using Bytes = std::vector<std::byte>;

// Converted assets in a directory, one file each. Everything in it can be rebuilt: an entry that is missing,
// stale, damaged or unreadable is only ever a miss. Several processes may share the directory.
class Store {
public:
	// Creates the directory if needed. Fails only if it cannot be used at all.
	[[nodiscard]] static std::expected<Store, std::string> open(std::filesystem::path root);

	[[nodiscard]] std::optional<Bytes> load(const CacheKey &key) const;

	// False if the entry could not be written; on Windows also if one is there that is being read or written. An entry is never seen half written.
	bool save(const CacheKey &key, std::span<const std::byte> data) const;

	// The cached data, or what build returns, which is then saved. A failed save is not an error.
	template <typename E>
	[[nodiscard]] std::expected<Bytes, E> getOrBuild(const CacheKey &key, const std::function<std::expected<Bytes, E>()> &build) {
		if (auto found = load(key)) {
			++hits_;
			return std::move(*found);
		}
		++misses_;
		auto built = build();
		if (built && !save(key, *built)) {
			++failedSaves_;
		}
		return built;
	}

	// Deletes entries of these converters that are not at the given version, and leftovers of interrupted
	// writes that are over an hour old. Touches only files the store made. Returns how many were deleted.
	std::size_t prune(std::span<const ConverterId> current) const;

	std::size_t hits() const { return hits_; }
	std::size_t misses() const { return misses_; }
	std::size_t failedSaves() const { return failedSaves_; }

	[[nodiscard]] std::filesystem::path pathOf(const CacheKey &key) const;

private:
	explicit Store(std::filesystem::path root) : root_(std::move(root)) {}

	std::filesystem::path root_;
	std::size_t hits_ = 0;
	std::size_t misses_ = 0;
	std::size_t failedSaves_ = 0;
};

// The user's cache directory for this program, see user::cacheDirectory.
[[nodiscard]] std::optional<std::filesystem::path> userCacheDirectory();

}  // namespace socom::cache
