#pragma once

#include <vector>

#include "vfs/iso9660.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// Random-access bytes a parser reads from. Archives are too large to load whole.
class Source {
public:
	Source() = default;
	Source(const Source &) = delete;
	Source &operator=(const Source &) = delete;
	virtual ~Source() = default;

	[[nodiscard]] virtual std::uint64_t size() const = 0;
	// Fills out completely or fails, also when the range is outside the source.
	[[nodiscard]] virtual std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out) = 0;
};

// A file of a disc. The tree must outlive it.
class FileSource final : public Source {
public:
	FileSource(vfs::IsoTree &tree, vfs::Entry file) : tree_(tree), file_(std::move(file)) {}
	std::uint64_t size() const override { return file_.size; }
	std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out) override {
		return tree_.read(file_, offset, out);
	}

private:
	vfs::IsoTree &tree_;
	vfs::Entry file_;
};

}  // namespace socom::formats
