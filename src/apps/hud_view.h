#pragma once

#include <map>
#include <memory>

#include "assets/library.h"
#include "drawable.h"
#include "hud/hud.h"
#include "screen.h"
#include "sim/simulation.h"

namespace socom::apps {

// The HUD of a mission over its picture. Only looks at the state.
class HudView {
public:
	// image: the disc again. level: the file with the mission's level. library must not go before it.
	[[nodiscard]] static std::expected<std::unique_ptr<HudView>, std::string> open(const std::string &image, cache::Store store, assets::Library &library, const std::string &level);

	// One step of 1/60 s. push: of the stick, 0 to 1. mate: who is the teammate, if there is one.
	[[nodiscard]] std::expected<void, std::string> step(const sim::State &state, float push, const sim::Person *mate);

	// For a renderer, which must not go before what is made.
	[[nodiscard]] std::expected<void, render::Error> prepare(render::Renderer &renderer);
	// Before that renderer goes.
	void release();
	// Adds it to a picture.
	void draw(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches);

private:
	struct Model {
		assets::Asset asset;
		formats::node::Matrix place{};
		std::optional<Drawable> drawable;
	};
	HudView() = default;

	assets::Screens screens_;
	std::optional<formats::Texts> texts_;
	std::map<std::uint32_t, std::string> names_;  // by type of character
	std::uint32_t playerType_ = 0;
	std::optional<hud::Hud> hud_;
	hud::State state_;
	std::vector<ui::Draw> draws_;
	std::map<hud::Hud::Piece::What, Model> models_;
	std::optional<Screen> screen_;
};

}  // namespace socom::apps
