#include "armory_models.h"

#include <cmath>

#include "armory.h"

namespace socom::apps {

std::optional<SlotView> slotView(std::size_t place) {
	using Rows = std::array<std::array<float, 3>, 3>;
	constexpr Rows kAhead{{{1, 0, 0}, {0, -1, 0}, {0, 0, 1}}};
	// Turned 20 degrees about y and tilted 20 about x.
	constexpr Rows kTilted{{{0.9397f, 0, -0.342f}, {-0.117f, -0.9397f, -0.3214f}, {0.3214f, -0.342f, 0.883f}}};
	constexpr std::array<std::optional<SlotView>, 8> kViews{{SlotView{{93.2f, 100.5f}, 10, kAhead}, SlotView{{261.0f, 100.5f}, 12.5f, kAhead},
		SlotView{{417.5f, 80.5f}, 10, kTilted}, SlotView{{417.5f, 120.5f}, 12.5f, kTilted}, SlotView{{417.5f, 160.6f}, 15, kAhead},
		SlotView{{32.0f, 161.7f}, 20, kAhead}, SlotView{{137.3f, 166.0f}, 15, kAhead}, SlotView{{262.0f, 160.6f}, 20, kAhead}}};
	return place < kViews.size() ? kViews[place] : std::nullopt;
}

std::optional<SlotView> helpView(std::size_t place) {
	constexpr std::array<std::optional<float>, 3> kAcross{357.2f, 347.0f, 357.0f};  // the middle, by place
	auto view = place < kAcross.size() && kAcross[place] ? slotView(place) : std::nullopt;
	if (view) {
		view->middle = {*kAcross[place], 108.1f};
	}
	return view;
}

void flatten(const Drawable &drawable, const assets::Asset &asset, const formats::node::Matrix &place, const SlotView &view, float turn,
			 std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) {
	constexpr float kAcross = 240, kDown = 136;  // half the screen in pixels
	const float c = std::cos(turn), s = std::sin(turn);
	const auto base = static_cast<std::uint32_t>(vertices.size());
	for (render::Vertex v : drawable.vertices) {
		std::array<float, 3> at{};
		for (std::size_t k = 0; k < 3; ++k) {
			at[k] = v.position[0] * place[k] + v.position[1] * place[4 + k] + v.position[2] * place[8 + k] + place[12 + k];
		}
		// Turned about y, then as the slot has it.
		const std::array<float, 3> turned{c * at[0] - s * at[2], at[1], s * at[0] + c * at[2]};
		std::array<float, 2> pixel = view.middle;
		for (std::size_t axis = 0; axis < 2; ++axis) {
			for (std::size_t k = 0; k < 3; ++k) {
				pixel[axis] += view.size * turned[k] * view.rows[k][axis];
			}
		}
		v.position = {pixel[0] / kAcross - 1, pixel[1] / kDown - 1, 0};
		v.color = {255, 255, 255, 255};
		vertices.push_back(v);
	}
	const std::vector<std::uint32_t> &order = asset.model.indices;
	for (render::Batch batch : drawable.batches) {
		const auto first = static_cast<std::uint32_t>(indices.size());
		for (std::size_t i = batch.first; i + 2 < batch.first + batch.count && i + 2 < order.size(); i += 3) {
			const auto &p = vertices[base + order[i]].position, &q = vertices[base + order[i + 1]].position, &r = vertices[base + order[i + 2]].position;
			// On the screen y is down here.
			if (!batch.material.hideClockwise || (q[0] - p[0]) * (p[1] - r[1]) - (p[1] - q[1]) * (r[0] - p[0]) < 0) {
				for (std::size_t k = 0; k < 3; ++k) {
					indices.push_back(base + order[i + k]);
				}
			}
		}
		batch.first = first;
		batch.count = static_cast<std::uint32_t>(indices.size()) - first;
		batch.material.flat = true;
		batch.material.writeDepth = false;
		batch.material.fogged = false;
		batch.material.hideClockwise = false;
		batches.push_back(batch);
	}
}

void ArmoryModels::load(assets::Library &library, const std::string &level, const assets::Armory &armory, const assets::Loadout &loadout, render::Renderer &renderer) {
	pieces_ = {};
	loaded_ = true;
	level_ = level;
	loadout_ = loadout;
	const auto &items = loadout.items;
	for (std::size_t i = 0; i < pieces_.size(); ++i) {
		const auto choice = choiceOf(armory, items[i]);
		if (!choice || choice->text == 0 || !slotView(i)) {
			continue;
		}
		// A weapon with what is on it.
		const std::vector<std::uint32_t> on = i == 0 ? std::vector<std::uint32_t>{items[5], items[6]} : i == 1 ? std::vector<std::uint32_t>{items[7]} : std::vector<std::uint32_t>{};
		auto parts = library.pictured(level, choice->text, on);
		if (!parts) {
			continue;
		}
		for (assets::Library::Pictured &part : *parts) {
			if (auto made = Drawable::make(renderer, part.asset)) {
				pieces_[i].push_back({std::move(part.asset), part.place, std::move(*made)});
			}
		}
	}
}

Screen::Models ArmoryModels::drawHelp(std::size_t place, double now) {
	constexpr double kTurn = 1;  // radians a second
	if (spun_ != place) {
		spun_ = place;
		since_ = now;
	}
	Screen::Models out;
	const auto view = helpView(place);
	if (place >= pieces_.size() || !view) {
		return out;
	}
	for (const Piece &piece : pieces_[place]) {
		if (piece.drawable) {
			flatten(*piece.drawable, piece.asset, piece.place, *view, static_cast<float>(-kTurn * (now - since_)), out.vertices, out.indices, out.batches);
		}
	}
	return out;
}

Screen::Models ArmoryModels::draw(std::optional<std::size_t> chosen, double now) {
	constexpr double kTurn = 1;  // radians a second
	if (chosen != spun_) {
		spun_ = chosen;
		since_ = now;
	}
	Screen::Models out;
	for (std::size_t i = 0; i < pieces_.size(); ++i) {
		const auto view = slotView(i);
		const float turn = chosen == i ? static_cast<float>(-kTurn * (now - since_)) : 0;
		for (const Piece &piece : pieces_[i]) {
			if (view && piece.drawable) {
				flatten(*piece.drawable, piece.asset, piece.place, *view, turn, out.vertices, out.indices, out.batches);
			}
		}
	}
	return out;
}

}  // namespace socom::apps
