#pragma once

#include <set>

#include "crowd.h"
#include "drawable.h"
#include "effects.h"
#include "hud_view.h"
#include "overlay.h"
#include "render/frustum.h"

namespace socom::apps {

// A level, the character and the other people together, in the renderer's terms. The level stays on the card.
class Scenery {
public:
	// What else is drawn, by its type.
	using Things = std::map<std::uint32_t, const assets::Asset *>;

	[[nodiscard]] static std::expected<Scenery, render::Error> make(render::Renderer &renderer, const assets::Asset &level, const assets::Asset &person, const Things &things, const assets::Asset &effects);

	// Begins a picture. Of the level only what it shows.
	void update(const assets::Asset &asset, const convert::Model &person, std::span<const Crowd::Shown> others, const std::set<std::uint32_t> &gone, std::span<const sim::Ground::Turn> turns, bool shown, const render::Matrix &seen, float seconds);
	// After what update drew.
	void add(const Effects::Shown &shown, const assets::Asset &asset);
	// Over everything that update drew.
	void cover(HudView &hud) { hud.draw(vertices_, indices_, batches_); }
	void cover(const Flat &flat);

	[[nodiscard]] render::Scene scene(const render::Matrix &seen, const std::array<float, 4> &clear, const render::Fog &fog, render::Phases *phases = nullptr) const { return {vertices_, indices_, seen, clear, batches_, fog, phases}; }

private:
	Scenery() = default;
	void addLevel(const assets::Asset &asset, std::size_t from, std::size_t to, const std::set<std::uint32_t> &gone, std::span<const sim::Ground::Turn> turns, const render::Frustum &frustum);
	void addBatch(const render::Batch &batch);
	void addModel(const convert::Model &model, const std::vector<render::Batch> &batches);

	Drawable level_, character_;
	Drawable effects_;                            // only textures
	std::map<std::uint32_t, Drawable> people_;    // by type
	std::optional<render::Geometry> geometry_;    // the level's, if it has any
	std::vector<render::Box> boxes_;              // of the level's batches, as the model has them
	// What is sent for each picture.
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace socom::apps
