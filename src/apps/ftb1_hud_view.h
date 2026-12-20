#pragma once

#include <map>
#include <memory>
#include <optional>

#include "assets/library.h"
#include "covering.h"
#include "drawable.h"
#include "formats/font.h"
#include "hud/ftb1_hud.h"
#include "paged.h"
#include "sim/combat.h"
#include "sim/story.h"

namespace socom::apps {

// Fireteam Bravo 1's HUD over a mission: the model HUD.mb of KEYSTONE.ZDB and the lines of GLOBAL.ZDB's font
// (docs/re/ui-hud-ftb1.md). Only looks at the state. Its pages: the map, and not yet the pause or team menu.
class Ftb1HudView final : public Covering, public Paged {
public:
	// level: the file with the mission's level. library must not go before it.
	[[nodiscard]] static std::expected<std::unique_ptr<Ftb1HudView>, std::string> open(assets::Library &library, const std::string &level);

	[[nodiscard]] hud::Page page() const override { return page_; }
	[[nodiscard]] bool offers(hud::Page page) const override { return page == hud::Page::Playing || page == hud::Page::Map; }
	void show(hud::Page page) override;
	void close() override { page_ = hud::Page::Playing; }
	// It closes only when told to.
	[[nodiscard]] bool takeClosed() override { return false; }

	// One step: what the HUD shows of the state. mate: who is the teammate, if there is one; arsenal and story: the mission's, if it has them.
	void step(const sim::State &state, const sim::Person *mate, const sim::Arsenal *arsenal, const sim::Story *story);
	// What is pressed on a page, once a step, after step.
	void press(const hud::Buttons &buttons);
	// What the picture is seen with, for the waypoints in it.
	void see(const render::Matrix &seen) { seen_ = seen; }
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
	void drawPieces(std::span<const hud::Ftb1Piece> pieces, std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) const;
	void drawLines(std::span<const hud::Ftb1Line> lines, std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) const;
	void drawMapLines(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) const;

	std::map<std::pair<std::vector<std::uint32_t>, std::uint32_t>, Model> models_;  // of the nodes that can be drawn, by path and texture
	std::map<std::vector<std::uint32_t>, formats::node::Matrix> places_;  // of every node, by path
	formats::Font font_;
	assets::Asset pages_;  // the font's textures
	std::optional<Drawable> pagesDrawn_;
	hud::Ftb1Facts facts_;
	std::vector<std::pair<std::string, sim::Vector>> marks_;  // of the story, by name and place
	sim::Vector from_{};  // the player
	render::Matrix seen_{};
	hud::Page page_ = hud::Page::Playing;
	std::vector<formats::LineMap> maps_;
	std::vector<formats::ObjectiveName> objectives_;
	std::vector<std::uint32_t> chosen_;  // the current objective's areas of the map
	std::optional<std::array<float, 2>> chosenAt_;  // and its place
	hud::MapView view_;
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
