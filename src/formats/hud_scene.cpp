#include "formats/hud_scene.h"

#include <algorithm>
#include <map>

namespace socom::formats {

namespace {

constexpr std::size_t kShownWord = 0x98, kMostNodes = 4096;
constexpr std::uint32_t kShown = 1;
constexpr std::size_t kCallsign = 0x1BC, kText = 0x20, kType = 0x24, kMostCallsigns = 256;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "HUD: " + what}; }

}  // namespace

std::expected<std::vector<SceneNode>, Error> parseScene(std::span<const std::byte> entry, const std::vector<Part> &parts, std::uint32_t name) {
	std::map<std::size_t, std::size_t> numbers;  // of meshes, by offset
	for (const Part &part : parts) {
		for (const ObjectRange &range : part.meshes) {
			numbers.emplace(range.offset, numbers.size());
		}
	}
	struct Pending {
		std::size_t at;
		std::size_t parent;
	};
	std::vector<SceneNode> out;
	std::vector<Pending> pending;
	for (const Part &part : parts) {
		for (const ObjectRange &range : part.secondary) {
			if (pending.empty() && node::fits(entry, range.offset, node::kSize) && le32(entry, range.offset + node::kHash) == name) {
				pending.push_back({range.offset, 0});
			}
		}
	}
	while (!pending.empty()) {
		const Pending now = pending.back();
		pending.pop_back();
		// This also ends a circle.
		if (out.size() >= kMostNodes || pending.size() > kMostNodes) {
			return std::unexpected(corrupt("too many nodes"));
		}
		if (!node::fits(entry, now.at, node::kSize)) {
			return std::unexpected(corrupt("node outside the entry"));
		}
		SceneNode one;
		one.name = le32(entry, now.at + node::kHash);
		one.parent = now.parent;
		one.shown = (le32(entry, now.at + kShownWord) & kShown) != 0;
		const node::Matrix own = node::readMatrix(entry, now.at + node::kMatrix);
		const auto meshes = node::readList(entry, now.at + node::kMeshes), children = node::readList(entry, now.at + node::kChildren);
		if (!meshes || !children || children->size() > kMostNodes || !node::isPlacement(own) || !std::ranges::all_of(own, [](float v) { return v > -1e6f && v < 1e6f; })) {
			return std::unexpected(corrupt("node"));
		}
		one.place = out.empty() ? own : node::multiply(own, out[now.parent].place);
		for (const std::size_t mesh : *meshes) {
			const auto number = numbers.find(mesh);
			if (number == numbers.end()) {
				return std::unexpected(corrupt("a mesh that is none of the entry's"));
			}
			one.meshes.push_back(number->second);
		}
		const std::size_t self = out.size();
		out.push_back(std::move(one));
		// So that the first child comes first.
		for (std::size_t i = children->size(); i > 0; --i) {
			pending.push_back({(*children)[i - 1], self});
		}
	}
	return out;
}

const SceneNode *findNode(const std::vector<SceneNode> &scene, std::span<const std::uint32_t> path) {
	std::size_t at = 0;
	for (const std::uint32_t name : path) {
		std::size_t next = at + 1;
		while (next < scene.size() && (scene[next].parent != at || scene[next].name != name)) {
			++next;
		}
		if (next >= scene.size()) {
			return nullptr;
		}
		at = next;
	}
	return scene.empty() ? nullptr : &scene[at];
}

std::expected<std::vector<Callsign>, Error> parseCallsigns(std::span<const std::byte> entry) {
	if (entry.size() < 8) {
		return std::unexpected(corrupt("callsigns shorter than their header"));
	}
	const std::size_t begin = le32(entry, 0), end = le32(entry, 4);
	if (begin > end || end > entry.size() || (end - begin) % kCallsign != 0 || (end - begin) / kCallsign > kMostCallsigns) {
		return std::unexpected(corrupt("callsigns"));
	}
	std::vector<Callsign> out;
	for (std::size_t at = begin; at < end; at += kCallsign) {
		out.push_back({le32(entry, at + kType), le32(entry, at + kText)});
	}
	return out;
}

}  // namespace socom::formats
