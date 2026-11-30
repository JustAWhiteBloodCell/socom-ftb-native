#pragma once

#include "assets/interface.h"
#include "render/renderer.h"
#include "ui/still.h"

namespace socom::apps {

// Draws of movies in the renderer's terms. The renderer that made it must outlive it.
class Screen {
public:
	[[nodiscard]] static std::expected<Screen, render::Error> make(render::Renderer &renderer, const assets::Screens &screens);

	// Good until the next one.
	[[nodiscard]] render::Scene scene(const std::vector<ui::Draw> &draws);

private:
	std::vector<render::Texture> textures_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace socom::apps
