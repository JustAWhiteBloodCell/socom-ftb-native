#include "screen.h"

namespace socom::apps {

std::expected<Screen, render::Error> Screen::make(render::Renderer &renderer, const assets::Screens &screens) {
	Screen out;
	for (const auto &[picture, clamped] : screens.textures) {
		auto made = renderer.makeTexture({{picture.width, picture.height}, picture.rgba}, {render::Filter::Linear, clamped[0], clamped[1]});
		if (!made) {
			return std::unexpected(made.error());
		}
		out.textures_.push_back(std::move(*made));
	}
	return out;
}

render::Scene Screen::scene(const std::vector<ui::Draw> &draws) {
	vertices_.clear();
	indices_.clear();
	batches_.clear();
	for (const ui::Draw &draw : draws) {
		render::Material material{};
		material.texture = draw.texture && *draw.texture < textures_.size() ? &textures_[*draw.texture] : nullptr;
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
	constexpr render::Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	return {vertices_, indices_, kIdentity, {0, 0, 0, 1}, batches_, {}};
}

}  // namespace socom::apps
