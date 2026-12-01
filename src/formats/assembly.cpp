#include "formats/assembly.h"

#include <algorithm>
#include <set>
#include <string>

namespace socom::formats {

namespace {

constexpr std::size_t kMaxDepth = 64;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "assembly: " + what}; }

std::expected<Assembly, Error> readAssembly(std::span<const std::byte> entry, std::size_t first, const std::set<std::size_t> &known) {
	struct Pending {
		std::size_t node;
		std::size_t depth;
		std::optional<std::size_t> above;
	};
	Assembly out;
	std::vector<Pending> pending{{first, 0, std::nullopt}};
	std::set<std::size_t> seen;
	while (!pending.empty()) {
		const Pending now = pending.back();
		pending.pop_back();
		if (!node::fits(entry, now.node, node::kSize)) {
			return std::unexpected(corrupt("node outside the entry"));
		}
		// No node has two parents. This also ends a circle.
		if (!seen.insert(now.node).second || now.depth > kMaxDepth) {
			return std::unexpected(corrupt("node tree"));
		}
		Assembly::Node one{le32(entry, now.node + node::kHash), now.above, node::readMatrix(entry, now.node + node::kMatrix), (le32(entry, now.node + node::kFlags) & 1) != 0, {}};
		auto meshes = node::readList(entry, now.node + node::kMeshes);
		const auto children = node::readList(entry, now.node + node::kChildren);
		if (!meshes || !children) {
			return std::unexpected(corrupt("list of a node"));
		}
		if (!node::isPlacement(one.place) || !std::ranges::all_of(*meshes, [&](std::size_t mesh) { return known.contains(mesh); })) {
			return std::unexpected(corrupt("node"));
		}
		one.meshes = std::move(*meshes);
		out.nodes.push_back(std::move(one));
		for (const std::size_t child : *children) {
			pending.push_back({child, now.depth + 1, out.nodes.size() - 1});
		}
		if (pending.size() > entry.size() / 4) {
			return std::unexpected(corrupt("node tree"));
		}
	}
	return out;
}

}  // namespace

std::expected<std::vector<Assembly>, Error> parseAssemblies(std::span<const std::byte> entry, const std::vector<Part> &parts) {
	std::vector<Assembly> out;
	for (const Part &part : parts) {
		std::set<std::size_t> known;
		for (const ObjectRange &mesh : part.meshes) {
			known.insert(mesh.offset);
		}
		for (const ObjectRange &range : part.secondary) {
			auto assembly = readAssembly(entry, range.offset, known);
			if (!assembly) {
				return std::unexpected(assembly.error());
			}
			if (std::ranges::any_of(assembly->nodes, [](const Assembly::Node &one) { return !one.meshes.empty(); })) {
				out.push_back(std::move(*assembly));
			}
		}
	}
	return out;
}

}  // namespace socom::formats
