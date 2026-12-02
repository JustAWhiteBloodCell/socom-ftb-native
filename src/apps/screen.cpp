#include "screen.h"

#include <algorithm>

namespace socom::apps {

namespace {

constexpr std::array<std::uint8_t, 4> kWhole{255, 255, 255, 255};

std::expected<render::Texture, render::Error> textureOf(render::Renderer &renderer, const assets::Screens::Texture &one) {
	return renderer.makeTexture({{one.picture.width, one.picture.height}, one.picture.rgba}, {render::Filter::Linear, one.clamped[0], one.clamped[1]});
}

}  // namespace

std::expected<Screen, render::Error> Screen::make(render::Renderer &renderer, const assets::Screens &screens) {
	Screen out;
	for (const assets::Screens::Texture &one : screens.textures) {
		auto made = textureOf(renderer, one);
		if (!made) {
			return std::unexpected(made.error());
		}
		out.textures_.push_back(std::move(*made));
		out.hashes_.push_back(one.hash);
	}
	return out;
}

bool Screen::show(render::Renderer &renderer, std::uint32_t texture, const assets::Screens::Texture &picture) {
	const auto place = std::ranges::find(hashes_, texture);
	if (place == hashes_.end()) {
		return false;
	}
	auto found = pictures_.find(picture.hash);
	if (found == pictures_.end()) {
		auto made = textureOf(renderer, picture);
		if (!made) {
			return false;
		}
		found = pictures_.emplace(picture.hash, std::move(*made)).first;
	}
	instead_[static_cast<std::size_t>(place - hashes_.begin())] = &found->second;
	return true;
}

std::expected<void, render::Error> Screen::film(render::Renderer &renderer, const render::Picture &picture) {
	auto made = renderer.makeTexture(picture, {render::Filter::Linear, true, true});
	if (!made) {
		return std::unexpected(made.error());
	}
	film_ = (film_ + 1) % films_.size();
	films_[film_].emplace(std::move(*made));
	filming_ = true;
	return {};
}

render::Scene Screen::scene(const std::vector<ui::Draw> &draws, std::span<const render::Vertex> vertices, std::span<const std::uint32_t> indices, const Models &models) {
	vertices_.clear();
	indices_.clear();
	batches_.clear();
	for (const ui::Draw &draw : draws) {
		render::Material material{};
		const auto instead = draw.texture ? instead_.find(*draw.texture) : instead_.end();
		material.texture = instead != instead_.end() ? instead->second : draw.texture && *draw.texture < textures_.size() ? &textures_[*draw.texture] : nullptr;
		material.blend = render::Blend::Mix;
		material.writeDepth = false;
		material.flat = true;
		batches_.push_back({static_cast<std::uint32_t>(indices_.size()), static_cast<std::uint32_t>(draw.vertices.size()), material});
		for (const ui::Vertex &v : draw.vertices) {
			indices_.push_back(static_cast<std::uint32_t>(vertices_.size()));
			// A movie's units are twentieths of a pixel of the PSP's screen.
			vertices_.push_back({{v.x / 4800 - 1, v.y / 2720 - 1, 0}, draw.color, {v.u, v.v}});
		}
	}
	if (filming_) {
		render::Material material{};
		material.texture = &*films_[film_];
		material.writeDepth = false;
		material.flat = true;
		batches_.push_back({static_cast<std::uint32_t>(indices_.size()), 6, material});
		const auto first = static_cast<std::uint32_t>(vertices_.size());
		for (const std::uint32_t corner : {0U, 1U, 2U, 2U, 1U, 3U}) {
			indices_.push_back(first + corner);
		}
		for (int corner = 0; corner < 4; ++corner) {
			const float u = static_cast<float>(corner % 2), v = static_cast<float>(corner / 2);
			vertices_.push_back({{2 * u - 1, 2 * v - 1, 0}, kWhole, {u, v}});
		}
	}
	if (!models.indices.empty()) {
		const auto base = static_cast<std::uint32_t>(vertices_.size()), first = static_cast<std::uint32_t>(indices_.size());
		for (const std::uint32_t index : models.indices) {
			indices_.push_back(base + index);
		}
		vertices_.insert(vertices_.end(), models.vertices.begin(), models.vertices.end());
		for (render::Batch batch : models.batches) {
			batch.first += first;
			batches_.push_back(batch);
		}
	}
	if (!indices.empty()) {
		render::Material material{};
		material.blend = render::Blend::Mix;
		material.writeDepth = false;
		material.flat = true;
		batches_.push_back({static_cast<std::uint32_t>(indices_.size()), static_cast<std::uint32_t>(indices.size()), material});
		for (const std::uint32_t index : indices) {
			indices_.push_back(static_cast<std::uint32_t>(vertices_.size()) + index);
		}
		vertices_.insert(vertices_.end(), vertices.begin(), vertices.end());
	}
	constexpr render::Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	return {vertices_, indices_, kIdentity, {0, 0, 0, 1}, batches_, {}};
}

}  // namespace socom::apps
