#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "drawable.h"
#include "formats/node.h"
#include "screen.h"

namespace socom::apps {

// Where the armory draws an item's model, by the places of assets::Loadout. docs/re/ui-missions.md, the models of the items.
struct SlotView {
	std::array<float, 2> middle{};  // in pixels of the PSP's screen, y down
	float size = 1;
	std::array<std::array<float, 3>, 3> rows{};  // what x, y and z of the model come to on the screen, y down
};
// As the game draws the player's items of the first mission; others may differ, docs/re/ui-missions.md.
[[nodiscard]] std::optional<SlotView> slotView(std::size_t place);
// The same on the page of more info, where only that item is drawn. None where that was not seen.
[[nodiscard]] std::optional<SlotView> helpView(std::size_t place);

// Adds the triangles of a model's piece in a slot, in the screen's clip coordinates, turned about y by so much, with its batches.
// What faces away is left out, as nothing is behind anything else there. Not lit.
void flatten(const Drawable &drawable, const assets::Asset &asset, const formats::node::Matrix &place, const SlotView &view, float turn,
			 std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches);

// The models of a loadout's items, made for a renderer, and drawn as the armory draws them.
class ArmoryModels {
public:
	// level: a file of the mission, for where its models are. Nothing is drawn of what cannot be made.
	void load(assets::Library &library, const std::string &level, const assets::Armory &armory, const assets::Loadout &loadout, render::Renderer &renderer);
	[[nodiscard]] bool of(const std::string &level, const assets::Loadout &loadout) const { return loaded_ && level_ == level && loadout_ == loadout; }
	// chosen: the place that turns, from when it was chosen, at so many seconds now.
	[[nodiscard]] Screen::Models draw(std::optional<std::size_t> chosen, double now);
	// Only the item of a place, on the page of more info.
	[[nodiscard]] Screen::Models drawHelp(std::size_t place, double now);
	// Before the renderer goes.
	void forget() { *this = {}; }

private:
	struct Piece {
		assets::Asset asset;
		formats::node::Matrix place{};
		std::optional<Drawable> drawable;
	};
	std::array<std::vector<Piece>, 8> pieces_{};
	bool loaded_ = false;
	std::string level_;
	assets::Loadout loadout_;
	std::optional<std::size_t> spun_;
	double since_ = 0;
};

}  // namespace socom::apps
