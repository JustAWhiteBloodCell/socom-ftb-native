#pragma once

#include <map>
#include <memory>
#include <optional>

#include "assets/library.h"
#include "covering.h"
#include "drawable.h"
#include "formats/font.h"
#include "hud/ftb1_hud.h"
#include "sim/combat.h"

namespace socom::apps {

// Fireteam Bravo 1's HUD over a mission: the model HUD.mb of KEYSTONE.ZDB and the lines of GLOBAL.ZDB's font
// (docs/re/ui-hud-ftb1.md). Only looks at the state. It has the playing HUD only: no map, pause or team menu.
class Ftb1HudView final : public Covering {
public:
	// library must not go before it.
	[[nodiscard]] static std::expected<std::unique_ptr<Ftb1HudView>, std::string> open(assets::Library &library);

	// One step: what the HUD shows of the state. mate: who is the teammate, if there is one; arsenal: the mission's, if it has one.
	void step(const sim::State &state, const sim::Person *mate, const sim::Arsenal *arsenal);
	[[nodiscard]] const hud::Ftb1Facts &facts() const { return facts_; }

	// For a renderer, which must not go before what is made.
	[[nodiscard]] std::expected<void, render::Error> prepare(render::Renderer &renderer);
	// Before that renderer goes.
	void release();
	void draw(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) override;

private:
	struct Model {
		assets::Asset asset;
		formats::node::Matrix place{};
		std::optional<Drawable> drawable;
	};
	Ftb1HudView() = default;

	std::map<std::vector<std::uint32_t>, Model> models_;                  // of the nodes that can be drawn, by path
	std::map<std::vector<std::uint32_t>, formats::node::Matrix> places_;  // of every node, by path
	formats::Font font_;
	assets::Asset pages_;  // the font's textures
	std::optional<Drawable> pagesDrawn_;
	hud::Ftb1Facts facts_;
};

// Releases it, if there still is one, when it goes. To be declared after the renderer it is prepared for.
class Ftb1HudRelease {
public:
	explicit Ftb1HudRelease(const std::unique_ptr<Ftb1HudView> &hud) : hud_(hud) {}
	Ftb1HudRelease(const Ftb1HudRelease &) = delete;
	Ftb1HudRelease &operator=(const Ftb1HudRelease &) = delete;
	~Ftb1HudRelease() {
		if (hud_) {
			hud_->release();
		}
	}

private:
	const std::unique_ptr<Ftb1HudView> &hud_;
};

}  // namespace socom::apps
