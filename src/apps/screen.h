#pragma once

#include <map>
#include <span>

#include "assets/interface.h"
#include "render/renderer.h"
#include "ui/still.h"

namespace socom::apps {

// Draws of movies in the renderer's terms. The renderer that made it must outlive it.
class Screen {
public:
	[[nodiscard]] static std::expected<Screen, render::Error> make(render::Renderer &renderer, const assets::Screens &screens);

	// A picture in place of the library's texture of a hash, until cleared. False if the library has no such texture, or no picture can be made.
	[[nodiscard]] bool show(render::Renderer &renderer, std::uint32_t texture, const assets::Screens::Texture &picture);
	void clear() { instead_.clear(); }

	// Good until the next one. The others, if there are any, are over the draws, in clip coordinates.
	[[nodiscard]] render::Scene scene(const std::vector<ui::Draw> &draws, std::span<const render::Vertex> vertices = {}, std::span<const std::uint32_t> indices = {});

private:
	std::vector<render::Texture> textures_;
	std::vector<std::uint32_t> hashes_;                           // of those
	std::map<std::uint32_t, render::Texture> pictures_;           // by their own hashes
	std::map<std::size_t, const render::Texture *> instead_;      // by places in textures_
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace socom::apps
