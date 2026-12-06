#include "formats/skeleton.h"

#include <algorithm>
#include <ranges>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kMaxNodes = 256;  // a bone's number is a byte
// docs/re/skeletons.md: a word of the node gives where its bone's record is, 0 if none. The record starts with a word
// whose high half is 2 for a bone, and whose low half is then its number.
constexpr std::size_t kBoneRecord = 0xD4;
constexpr std::uint32_t kIsBone = 2;

std::expected<std::optional<std::uint8_t>, Error> boneOf(std::span<const std::byte> entry, std::size_t at) {
	if (!node::fits(entry, at, kBoneRecord + 4)) {
		return std::unexpected(Error{ErrorCode::Corrupt, "skeleton: node outside the entry"});
	}
	const std::size_t record = le32(entry, at + kBoneRecord);
	if (record == 0) {
		return std::nullopt;
	}
	if (!node::fits(entry, record, 4)) {
		return std::unexpected(Error{ErrorCode::Corrupt, "skeleton: bone record outside the entry"});
	}
	const std::uint32_t word = le32(entry, record);
	if (word >> 16 != kIsBone) {
		return std::nullopt;
	}
	if ((word & 0xFFFF) >= kMaxNodes) {
		return std::unexpected(Error{ErrorCode::Corrupt, "skeleton: bone number"});
	}
	return static_cast<std::uint8_t>(word & 0xFFFF);
}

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
		const auto bone = boneOf(entry, now.node);
		if (!bone) {
			return std::unexpected(bone.error());
		}
		if (*bone && std::ranges::any_of(out.nodes, [&](const SkeletonNode &other) { return other.bone == *bone; })) {
			return std::unexpected(corrupt("two bones with one number"));
		}
		const SkeletonNode read{le32(entry, now.node + node::kHash), now.parent, node::readMatrix(entry, now.node + node::kMatrix), *bone};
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
