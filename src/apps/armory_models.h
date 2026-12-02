#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "drawable.h"
#include "formats/node.h"

namespace socom::apps {

// Where the armory draws an item's model, by the places of assets::Loadout. docs/re/ui-missions.md, the models of the items.
struct SlotView {
	std::array<float, 2> middle{};  // in pixels of the PSP's screen, y down
	float size = 1;
	std::array<std::array<float, 3>, 3> rows{};  // what x, y and z of the model come to on the screen, y down
};
// None for the place of the secondary's attachment, which was not seen.
[[nodiscard]] std::optional<SlotView> slotView(std::size_t place);

// Adds the triangles of a model's piece in a slot, in the screen's clip coordinates, turned about y by so much, with its batches.
// What faces away is left out, as nothing is behind anything else there. Not lit.
void flatten(const Drawable &drawable, const assets::Asset &asset, const formats::node::Matrix &place, const SlotView &view, float turn,
			 std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches);

}  // namespace socom::apps
