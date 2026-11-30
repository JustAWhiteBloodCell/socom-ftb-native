#pragma once

#include <memory>

#include "vfs/tree.h"

namespace socom::vfs {

// The file tree of an ISO9660 disc. The whole tree is read and checked at open, so a damaged
// directory is found there and not in the middle of a game.
class IsoTree final : public Tree {
public:
	[[nodiscard]] static std::expected<IsoTree, Error> open(std::unique_ptr<disc::Disc> disc);

	[[nodiscard]] const Entries &entries() const override { return entries_; }
	[[nodiscard]] std::expected<void, Error> read(const Entry &file, std::uint64_t offset, std::span<std::byte> out) override;

private:
	std::unique_ptr<disc::Disc> disc_;
	Entries entries_;
};

}  // namespace socom::vfs
