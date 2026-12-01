#include "scenes.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::apps {

namespace {

constexpr std::uint32_t kCamera = 0x3B1CEE05;  // of "camera"
constexpr std::uint32_t kWeapon = 0x6933A7E6;  // of "weapon"

struct Now {
	const formats::Motion *motion = nullptr;
	float time = 0;
};

Now nowOf(const sim::Story &story, const sim::Moving &one) {
	const auto &motions = story.program.motions;
	return {one.motion < motions.size() ? &motions[one.motion] : nullptr, static_cast<float>(one.steps) * sim::rules::kStep};
}

// What a rotation turns a way to.
sim::Vector turned(const formats::Motion::Quaternion &q, const sim::Vector &v) {
	const auto &[x, y, z, w] = q;
	const sim::Vector t{2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])};
	return {v[0] + w * t[0] + y * t[2] - z * t[1], v[1] + w * t[1] + z * t[0] - x * t[2], v[2] + w * t[2] + x * t[1] - y * t[0]};
}

}  // namespace

Flat tint(std::uint32_t color, float share) {
	const auto part = [color](int shift) { return static_cast<std::uint8_t>(color >> shift & 0xFF); };
	const auto alpha = static_cast<std::uint8_t>(std::lround(share * static_cast<float>(color >> 24)));
	Flat out;
	if (alpha > 0) {
		const std::array<std::uint8_t, 4> all{part(16), part(8), part(0), alpha};
		out.vertices = {{{-1, -1, 0}, all}, {{1, -1, 0}, all}, {{1, 1, 0}, all}, {{-1, 1, 0}, all}};
		out.indices = {0, 1, 2, 0, 2, 3};
	}
	return out;
}

std::optional<Chase> sceneCamera(const sim::Story &story, const sim::State &state) {
	const auto found = std::ranges::find(state.moving, kCamera, &sim::Moving::object);
	if (state.scene.script == 0 || found == state.moving.end()) {
		return std::nullopt;
	}
	const Now now = nowOf(story, *found);
	const auto place = now.motion != nullptr ? now.motion->placeAt(now.time) : std::nullopt;
	const auto turn = now.motion != nullptr ? now.motion->turnAt(now.time) : std::nullopt;
	if (!place || !turn) {
		return std::nullopt;
	}
	// It looks along its own -z. That it may lean is left out.
	const sim::Vector way = turned(*turn, {0, 0, -1});
	return Chase{*place, std::atan2(way[0], way[2]), std::asin(std::clamp(way[1], -1.0f, 1.0f)), Chase{}.scale};
}

std::optional<Character::Posed> scenePose(const assets::Asset &asset, const sim::Story &story, const sim::State &state, std::uint32_t name) {
	if (state.scene.script == 0) {
		return std::nullopt;
	}
	const auto partOf = [&](std::uint32_t object) -> Now {
		const auto found = std::ranges::find_if(state.moving, [&](const sim::Moving &one) { return one.owner == name && one.object == object; });
		return found == state.moving.end() ? Now{} : nowOf(story, *found);
	};
	// All of them is in the world, and the parts each on what they hang from.
	const Now all = partOf(name);
	const auto place = all.motion != nullptr ? all.motion->placeAt(all.time) : std::nullopt;
	const auto turn = all.motion != nullptr ? all.motion->turnAt(all.time) : std::nullopt;
	if (!place || !turn) {
		return std::nullopt;
	}
	sim::Player stands;
	stands.position = *place;
	const sim::Vector way = turned(*turn, {0, 0, -1});
	stands.yaw = std::atan2(way[0], way[2]);
	const auto nodeOf = [&](std::uint32_t hash) {
		convert::LocalPose::Node out;
		const Now now = partOf(hash);
		const auto by = now.motion != nullptr ? now.motion->turnAt(now.time) : std::nullopt;
		const auto at = now.motion != nullptr ? now.motion->placeAt(now.time) : std::nullopt;
		if (by) {
			out = {true, *by, at.value_or(formats::Motion::Vector{})};
		}
		return out;
	};
	std::vector<std::vector<convert::Matrix>> bones;
	std::vector<convert::Matrix> carried;
	for (std::size_t i = 0; i < asset.pieces.size(); ++i) {
		const auto &skeleton = asset.pieces[i].skeleton;
		convert::LocalPose pose;
		for (std::size_t k = 0; skeleton && k < skeleton->nodes.size(); ++k) {
			pose.nodes.push_back(k > 0 ? nodeOf(skeleton->nodes[k].hash) : convert::LocalPose::Node{});
		}
		pose.weapon = nodeOf(kWeapon);
		bones.push_back(skeleton ? convert::matrices(*skeleton, pose) : std::vector<convert::Matrix>{});
		if (i == 0) {
			carried = assets::carriedPlaces(asset, pose);
		}
	}
	return Character::standing(asset, std::move(bones), stands, std::move(carried));
}

}  // namespace socom::apps
