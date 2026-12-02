#include "team_soldier.h"

#include <algorithm>

namespace socom::apps {

namespace {

// docs/re/ui-missions.md: where the root is from the eye, and the HUD's projection.
constexpr std::array<float, 3> kRoot{-5, -10, -40};
constexpr float kAcross = 1.571045f, kUpward = 2.7724f;

}  // namespace

std::optional<std::array<float, 2>> TeamSoldier::onScreen(const std::array<float, 3> &at) {
	const float far = -at[2];
	if (far <= 1e-3f) {
		return std::nullopt;
	}
	return std::array{at[0] * kAcross / far, -at[1] * kUpward / far};
}

std::array<float, 3> TeamSoldier::skinned(const convert::Unposed &vertex, const std::vector<convert::Matrix> &palette) {
	std::array<float, 3> out{};
	float all = 0;
	for (std::size_t i = 0; i < vertex.weights.size(); ++i) {
		const float w = vertex.weights[i];
		if (w <= 0 || vertex.bones[i] >= palette.size()) {
			continue;
		}
		const convert::Matrix &m = palette[vertex.bones[i]];
		for (std::size_t k = 0; k < 3; ++k) {
			out[k] += w * (vertex.position[0] * m[k] + vertex.position[1] * m[4 + k] + vertex.position[2] * m[8 + k] + m[12 + k]);
		}
		all += w;
	}
	return all > 0 ? out : vertex.position;
}

std::optional<std::size_t> TeamSoldier::place(std::uint32_t who, std::size_t characters) {
	if (who < kPlayer || who > kLast || who > characters) {
		return std::nullopt;
	}
	return who - kPlayer;
}

void TeamSoldier::load(assets::Library &library, const std::string &level, std::uint32_t who, std::span<const std::uint32_t> items, render::Renderer &renderer) {
	*this = {};
	loaded_ = true;
	level_ = level;
	who_ = who;
	items_.assign(items.begin(), items.end());
	// The characters' order is the CHAR entry's.
	const auto person = [&]() -> std::expected<assets::Asset, assets::Error> {
		const auto arms = library.arms(level);
		if (!arms) {
			return std::unexpected(arms.error());
		}
		const auto &types = arms->characters.types;
		const auto at = place(who, types.size());
		if (!at) {
			return std::unexpected(assets::Error{assets::ErrorCode::OutOfRange, level + ": no such character for the team screen"});
		}
		return library.dressed(level, *at, items.empty() ? std::span<const std::uint32_t>(types[*at].items) : items);
	};
	auto asset = person();
	if (!asset) {
		return;
	}
	auto unposed = assets::unposed(*asset);
	auto made = Drawable::make(renderer, *asset);
	if (!unposed || !made || unposed->size() != made->vertices.size()) {
		return;
	}
	unposed_ = std::move(*unposed);
	drawable_ = std::move(*made);
	character_.emplace(library, std::move(*asset), kClip);
}

Screen::Models TeamSoldier::draw(double now) {
	Screen::Models out;
	if (!character_ || !drawable_) {
		return out;
	}
	constexpr float kLongest = 0.25f;  // a step after a pause is no longer than that
	const float passed = last_ ? static_cast<float>(std::clamp(now - *last_, 0.0, static_cast<double>(kLongest))) : 0;
	last_ = now;
	const sim::Player still;
	character_->step(still, {0, 0}, passed);
	const Character::Posed posed = character_->posed(still);
	std::vector<render::Vertex> flat = drawable_->vertices;
	std::vector<bool> seen(flat.size(), false);
	for (std::size_t i = 0; i < flat.size(); ++i) {
		const auto at = skinned(unposed_[i], posed.palette);
		// Its front towards the eye: half a turn about y.
		const auto pixel = onScreen({-at[0] + kRoot[0], at[1] + kRoot[1], -at[2] + kRoot[2]});
		seen[i] = pixel.has_value();
		flat[i].position = pixel ? std::array{(*pixel)[0], (*pixel)[1], 0.0f} : std::array<float, 3>{};
		flat[i].color = {255, 255, 255, 255};
	}
	const std::vector<std::uint32_t> &order = character_->asset().model.indices;
	out.vertices = std::move(flat);
	for (render::Batch batch : drawable_->batches) {
		const auto first = static_cast<std::uint32_t>(out.indices.size());
		for (std::size_t i = batch.first; i + 2 < batch.first + batch.count && i + 2 < order.size(); i += 3) {
			const auto &p = out.vertices[order[i]].position, &q = out.vertices[order[i + 1]].position, &r = out.vertices[order[i + 2]].position;
			if (!seen[order[i]] || !seen[order[i + 1]] || !seen[order[i + 2]]) {
				continue;
			}
			// y is down, so what faces the eye turns the other way.
			if (!batch.material.hideClockwise || (q[0] - p[0]) * (p[1] - r[1]) - (p[1] - q[1]) * (r[0] - p[0]) < 0) {
				out.indices.insert(out.indices.end(), {order[i], order[i + 1], order[i + 2]});
			}
		}
		batch.first = first;
		batch.count = static_cast<std::uint32_t>(out.indices.size()) - first;
		batch.material.flat = true;
		batch.material.writeDepth = false;
		batch.material.fogged = false;
		batch.material.hideClockwise = false;
		out.batches.push_back(batch);
	}
	return out;
}

}  // namespace socom::apps
