#pragma once

#include <array>
#include <map>
#include <optional>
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

	// A film's picture over all of it, until ended. No more than one between two pictures of the screen.
	[[nodiscard]] std::expected<void, render::Error> film(render::Renderer &renderer, const render::Picture &picture);
	void endFilm() { filming_ = false; }

	// Models over the movies: triangles in clip coordinates, with batches of their own textures.
	struct Models {
		std::vector<render::Vertex> vertices;
		std::vector<std::uint32_t> indices;
		std::vector<render::Batch> batches;
	};
	// Good until the next one. The others, if there are any, are over the draws and models, in clip coordinates.
	[[nodiscard]] render::Scene scene(const std::vector<ui::Draw> &draws, std::span<const render::Vertex> vertices = {}, std::span<const std::uint32_t> indices = {},
									  const Models &models = {});

private:
	std::vector<render::Texture> textures_;
	std::vector<std::uint32_t> hashes_;                           // of those
	std::map<std::uint32_t, render::Texture> pictures_;           // by their own hashes
	std::map<std::size_t, const render::Texture *> instead_;      // by places in textures_
	std::array<std::optional<render::Texture>, 4> films_;         // pictures that the device may still draw, in turn
	std::size_t film_ = 0;
	bool filming_ = false;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace socom::apps
