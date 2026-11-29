#include "formats/skeleton.h"

#include <algorithm>
#include <ranges>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kMaxNodes = 256;  // a bone's number is a byte

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "skeleton: " + what}; }

std::expected<Skeleton, Error> readSkeleton(std::span<const std::byte> entry, std::size_t first) {
	struct Pending {
		std::size_t node;
		std::size_t parent;
	};
	Skeleton out;
	std::vector<Pending> pending{{first, 0}};
	while (!pending.empty()) {
		const Pending now = pending.back();
		pending.pop_back();
		// This also ends a circle.
		if (out.nodes.size() == kMaxNodes || pending.size() > kMaxNodes) {
			return std::unexpected(corrupt("too many nodes"));
		}
		if (!node::fits(entry, now.node, node::kSize)) {
			return std::unexpected(corrupt("node outside the entry"));
		}
		const SkeletonNode read{le32(entry, now.node + node::kHash), now.parent, node::readMatrix(entry, now.node + node::kMatrix)};
		if (!node::isPlacement(read.rest)) {
			return std::unexpected(corrupt("node matrix"));
		}
		const auto children = node::readList(entry, now.node + node::kChildren);
		if (!children) {
			return std::unexpected(children.error());
		}
		// Backwards, so that they come off in the file's order.
		for (const std::size_t child : *children | std::views::reverse) {
			pending.push_back({child, out.nodes.size()});
		}
		out.nodes.push_back(read);
	}
	return out;
}

}  // namespace

std::expected<std::optional<Skeleton>, Error> findSkeleton(std::span<const std::byte> entry, const std::vector<Part> &parts, std::size_t mesh) {
	for (const Part &part : parts) {
		for (const ObjectRange &range : part.secondary) {
			if (!node::fits(entry, range.offset, node::kSize)) {
				continue;
			}
			const auto children = node::readList(entry, range.offset + node::kChildren);
			if (!children) {
				return std::unexpected(children.error());
			}
			for (const std::size_t child : *children) {
				if (!node::fits(entry, child, node::kSize)) {
					return std::unexpected(corrupt("node outside the entry"));
				}
				const auto meshes = node::readList(entry, child + node::kMeshes);
				if (!meshes) {
					return std::unexpected(meshes.error());
				}
				if (std::ranges::contains(*meshes, mesh)) {
					return readSkeleton(entry, child);
				}
			}
		}
	}
	return std::nullopt;
}

}  // namespace socom::formats
