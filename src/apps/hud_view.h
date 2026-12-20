#pragma once

#include <map>
#include <memory>

#include "armory_models.h"
#include "covering.h"
#include "assets/library.h"
#include "drawable.h"
#include "drop_page.h"
#include "formats/map_lines.h"
#include "hud/hud.h"
#include "hud/messages.h"
#include "paged.h"
#include "screen.h"
#include "sim/action.h"
#include "sim/combat.h"
#include "sim/story.h"

namespace socom::apps {

// The hash of the text that says what is offered, or 0. docs/re/ui-hud.md
[[nodiscard]] std::uint32_t offerText(const sim::Story &story, const sim::State &state, const sim::Offer &offer);

// Where the map goes for an objective, by its place in the story: x and z. docs/re/ui-hud.md
[[nodiscard]] std::optional<std::array<float, 2>> objectivePlace(const sim::Story &story, const sim::State &state, std::size_t number, const formats::ObjectiveText &text);

// The HUD of a mission over its picture. Only looks at the state.
class HudView final : public Covering, public Paged {
public:
	// level: the file with the mission's level. library must not go before it.
	[[nodiscard]] static std::expected<std::unique_ptr<HudView>, std::string> open(cache::Store store, assets::Library &library, const std::string &level);

	// What the HUD is told besides the state.
	struct Seen {
		const sim::Arsenal *arsenal = nullptr;  // of the mission, if it has one
		const sim::Scatter *scatter = nullptr;  // the game's, with the arsenal
		const sim::Story *story = nullptr;
		const sim::Person *mate = nullptr;  // who is the teammate, if there is one
		bool plants = false;  // whether the crosshair is where the teammate can plant a satchel
		hud::Over over = hud::Over::Nobody;
		std::vector<sim::Vector> path;  // where what is held would fly
		std::optional<float> range;  // to what the binoculars are on
		bool photo = false;          // and whether that can be photographed
		std::span<const sim::Standing> objectives;
		hud::Buttons buttons;
		bool inverted = false;  // of what the pause menu can change
		sim::Offer offer;       // what can be done here by hand
		int strikes = 0;        // that could be called at first
		std::uint32_t placeText = 0;  // what else the teammate can do there than plant, by the hash of its words
		int drops = 1;                // supply drops that could be called at first
	};
	// One step of 1/60 s.
	[[nodiscard]] std::expected<void, std::string> step(const sim::State &state, const Seen &seen);

	// The page on the screen. While it is not the one of playing, the mission waits.
	[[nodiscard]] hud::Page page() const override { return state_.page; }
	[[nodiscard]] bool offers(hud::Page) const override { return true; }
	void close() override { hud::Hud::close(state_); }
	void show(hud::Page page) override { hud::Hud::show(state_, page, state_.facts); }
	enum class Choice { Resume, Restart, Abort, Invert };
	// Of the pause menu, once.
	[[nodiscard]] std::optional<Choice> takeChoice();

	// The sounds its movies have asked for since.
	[[nodiscard]] std::vector<std::uint32_t> takeSounds() { return std::exchange(state_.heard, {}); }
	// Of a page, once: whether it is over. And of the team menu, what was chosen in it.
	enum class Order { FireAtWill, HoldFire, Follow, HoldPosition, MoveTo, Cover, Plant, Deploy };
	[[nodiscard]] bool takeClosed() override { return std::exchange(state_.closed, false); }
	[[nodiscard]] std::optional<Order> takeOrder();
	// Of Deploy, the place of what is to be thrown among what the teammate carries.
	[[nodiscard]] std::size_t deployed() const { return deployed_; }

	// The armory of a supply drop, over all else from the next step until it is left. armory must not go before it.
	void openDrop(const assets::Armory &armory, DropPage::Kept kept);
	[[nodiscard]] bool dropOpen() const { return drop_.has_value(); }
	// Once it is left: what the player has chosen.
	[[nodiscard]] std::optional<assets::Loadout> takeDropped() { return std::exchange(dropped_, std::nullopt); }

	// Has pictures of what is carried, where the disc has them. Before prepare.
	void picture(assets::Library &library, const std::string &level, const sim::Arsenal &arsenal);
	// For a renderer, which must not go before what is made.
	[[nodiscard]] std::expected<void, render::Error> prepare(render::Renderer &renderer);
	// Before that renderer goes.
	void release();
	// What the picture is seen with, for what is marked in it.
	void see(const render::Matrix &seen) { seen_ = seen; }
	// Adds it to a picture.
	void draw(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) override;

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
	std::string mission_;
	std::array<std::string, 6> words_;  // of the pause menu
	std::vector<formats::LineMap> maps_;
	std::vector<formats::ObjectiveText> objectives_;
	bool madeUp_ = false;  // which of them are secondary is then chosen each time, and not in the file
	std::array<std::uint32_t, 4> stars_{};  // textures: primary and secondary, and done
	std::optional<hud::Hud> hud_;
	std::optional<ui::Session> dropSession_;
	ui::SessionState dropState_;
	std::optional<DropPage> drop_;
	std::optional<assets::Loadout> dropped_;
	bool leaving_ = false;  // it was asked whether to leave the drop
	ArmoryModels dropModels_;  // of what is shown there
	assets::Library *library_ = nullptr;  // for them, and the level they are of
	std::string level_;
	render::Renderer *renderer_ = nullptr;
	std::uint64_t steps_ = 0;
	hud::State state_;
	std::vector<ui::Draw> draws_;
	std::vector<hud::Message> messages_;
	bool scene_ = false;  // whether one is on
	std::vector<std::pair<std::string, sim::Vector>> marks_;
	std::vector<sim::Vector> path_;
	float dazzle_ = 0;  // of the player
	std::array<std::string, 4> sides_, placeSides_, orders_;  // of the team menu
	std::uint32_t placeText_ = 0;  // as it opened
	std::size_t deployed_ = 0;
	std::string told_;  // the last order, and for how long it is still shown
	float toldFor_ = 0;
	sim::Vector from_{};  // the player
	render::Matrix seen_{};
	bool wasDown_ = false, hadFailed_ = false;  // the teammate, and the mission, in the step before
	std::vector<sim::Standing> before_;  // of the objectives, in the step before
	std::string failed_;
	std::map<std::string, std::string> down_, lost_;  // what is said of someone, by their callsign
	std::map<hud::Hud::Piece::What, Model> models_;
	std::array<std::vector<Model>, 6> pictures_;  // of the items
	std::optional<Screen> screen_;
};

// Releases a HUD, if there still is one, when it goes. To be declared after the renderer that the HUD is prepared for.
class HudRelease {
public:
	explicit HudRelease(const std::unique_ptr<HudView> &hud) : hud_(hud) {}
	HudRelease(const HudRelease &) = delete;
	HudRelease &operator=(const HudRelease &) = delete;
	~HudRelease() {
		if (hud_) {
			hud_->release();
		}
	}

private:
	const std::unique_ptr<HudView> &hud_;
};

}  // namespace socom::apps
