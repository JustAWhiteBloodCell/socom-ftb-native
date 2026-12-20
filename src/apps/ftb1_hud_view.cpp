#include "ftb1_hud_view.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "formats/hud_scene.h"
#include "formats/mesh.h"
#include "formats/names.h"
#include "formats/source.h"
#include "formats/zdb.h"
#include "formats/texture.h"
#include "convert/texture.h"

namespace socom::apps {

namespace {

constexpr std::string_view kModels = "PSP_GAME/USRDIR/RUN/KEYSTONE.ZDB", kGlobal = "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB";
// How the game draws HUD.mb, measured in one frame (docs/re/ui-hud-ftb1.md): 283 away, through the front end's projection.
constexpr float kEye = 283, kAcross = 1.428f, kUpward = 2.52f;
// Its lines: a texel is 4/7 of a pixel, and a line's top about 9.5 pixels above its node (docs/re/ui-hud-ftb1.md).
constexpr float kTexel = 4.0f / 7.0f, kAbove = 9.5f;
constexpr float kWide = 480, kHigh = 272;

std::expected<std::vector<std::byte>, std::string> entryOf(vfs::Tree &tree, std::string_view file, std::string_view type) {
	const vfs::Entry *found = tree.find(std::string(file));
	if (found == nullptr || found->directory) {
		return std::unexpected(std::string(file) + ": no such file on the disc");
	}
	formats::FileSource source(tree, *found);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(std::string(file) + ": " + zdb.error().message);
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == type) {
			auto bytes = zdb->load(entry);
			return bytes ? std::expected<std::vector<std::byte>, std::string>(std::move(*bytes)) : std::unexpected(std::string(file) + ": " + bytes.error().message);
		}
	}
	return std::unexpected(std::string(file) + ": no " + std::string(type) + " entry");
}

// Where a point of the HUD's scene is on the screen, in clip coordinates, y down.
std::array<float, 2> clip(float x, float y, float z) {
	const float far = kEye - z;
	return {x * kAcross / far, -y * kUpward / far};
}

// Every path that the playing HUD can draw, with the texture it is drawn with.
std::set<std::pair<std::vector<std::uint32_t>, std::uint32_t>> wanted() {
	std::set<std::pair<std::vector<std::uint32_t>, std::uint32_t>> out;
	for (int stance = 0; stance < 3; ++stance) {
		for (const bool goes : {false, true}) {
			hud::Ftb1Facts facts;
			facts.player.stance = stance;
			facts.mate = hud::Ftb1Facts::Who{1, 0, goes};
			facts.ammo = hud::Ftb1Facts::Ammo{};
			facts.toMate = std::array<float, 2>{0, 1};
			facts.marks.push_back({});
			for (const hud::Ftb1Shown &shown : {hud::ftb1Playing(facts), hud::ftb1Map(facts, {})}) {
				for (const hud::Ftb1Piece &piece : shown.pieces) {
					out.emplace(piece.path, piece.texture);
				}
			}
		}
	}
	return out;
}

// A texture of the entry by its hash.
std::expected<assets::Texture, std::string> textureOf(cache::Store store, std::span<const std::byte> entry, const std::vector<formats::Part> &parts, std::uint32_t hash) {
	for (const formats::Part &part : parts) {
		for (const formats::ObjectRange &range : part.textures) {
			const auto record = entry.subspan(range.offset, range.size);
			const auto info = formats::parseTexture(record);
			if (!info || info->hash != hash) {
				continue;
			}
			auto picture = convert::convertTexture(store, record);
			if (!picture) {
				return std::unexpected(picture.error().message);
			}
			return assets::Texture{std::move(*picture), info->blend, info->translucent, info->clamped};
		}
	}
	return std::unexpected(std::string(kModels) + ": a texture of the HUD is missing");
}

}  // namespace

std::expected<std::unique_ptr<Ftb1HudView>, std::string> Ftb1HudView::open(assets::Library &library, const std::string &level) {
	std::unique_ptr<Ftb1HudView> out(new Ftb1HudView());
	auto maps = library.lineMaps(level);
	if (!maps) {
		return std::unexpected(maps.error().message);
	}
	out->maps_ = std::move(*maps);
	auto objectives = library.objectiveNames(level);
	if (!objectives) {
		return std::unexpected(objectives.error().message);
	}
	out->objectives_ = std::move(*objectives);
	vfs::Tree &tree = library.tree();
	const auto entry = entryOf(tree, kModels, "ASST");
	const auto parts = entry ? formats::parseParts(*entry) : std::unexpected(formats::Error{disc::ErrorCode::OutOfRange, entry.error()});
	const auto scene = parts ? formats::parseScene(*entry, *parts, formats::nameHash("HUD.mb")) : std::unexpected(parts.error());
	const auto entries = library.entries(std::string(kModels));
	if (!scene || !entries || entries->empty()) {
		return std::unexpected(!scene ? scene.error().message : !entries ? entries.error().message : std::string(kModels) + ": no models");
	}
	if (scene->empty()) {
		return std::unexpected(std::string(kModels) + ": no HUD.mb");
	}
	// Each node's path of names below HUD.mb, parents first.
	std::vector<std::vector<std::uint32_t>> paths(scene->size());
	for (std::size_t i = 1; i < scene->size(); ++i) {
		paths[i] = paths[(*scene)[i].parent];
		paths[i].push_back((*scene)[i].name);
		out->places_.emplace(paths[i], (*scene)[i].place);
	}
	for (const auto &[path, texture] : wanted()) {
		const auto found = std::ranges::find(paths, path);
		if (found == paths.end() || found == paths.begin() || (*scene)[static_cast<std::size_t>(found - paths.begin())].meshes.empty()) {
			return std::unexpected(std::string(kModels) + ": HUD.mb has no mesh at a node the HUD draws");
		}
		const formats::SceneNode &node = (*scene)[static_cast<std::size_t>(found - paths.begin())];
		auto asset = library.load(std::string(kModels), entries->front().index, node.meshes.front());
		if (!asset) {
			return std::unexpected(asset.error().message);
		}
		if (asset->pieces.empty()) {
			return std::unexpected(std::string(kModels) + ": a piece of the HUD without a mesh");
		}
		// Its colors as they are: the HUD is not lit.
		const formats::Mesh mesh = asset->pieces.front().mesh;
		asset->model = {};
		convert::append(asset->model, asset->pieces.front().object, mesh);
		if (texture != 0) {
			auto own = textureOf(library.store(), *entry, *parts, texture);
			if (!own) {
				return std::unexpected(own.error());
			}
			for (convert::Model::Batch &batch : asset->model.batches) {
				asset->textures.insert_or_assign(batch.material.texture, *own);
			}
		}
		out->models_.emplace(std::pair{path, texture}, Model{std::move(*asset), node.place, {}});
	}
	const auto bytes = entryOf(tree, kGlobal, "FONT");
	auto fonts = bytes ? formats::readFonts(*bytes) : std::unexpected(disc::Error{disc::ErrorCode::OutOfRange, bytes.error()});
	if (!fonts || fonts->empty()) {
		return std::unexpected(std::string(kGlobal) + ": " + (fonts ? std::string("no fonts") : fonts.error().message));
	}
	// Its fonts have the same glyphs (docs/re/ui-hud-ftb1.md); which one the HUD names is not known.
	out->font_ = std::move(fonts->front());
	out->pages_ = library.pictures(out->font_.textures);
	if (!out->pages_.textures.contains(out->font_.textures[0])) {
		return std::unexpected(std::string(kGlobal) + ": the font's letters are not on the disc");
	}
	return out;
}

void Ftb1HudView::show(hud::Page page) {
	if (!offers(page)) {
		return;
	}
	page_ = page;
	// It opens on the player (ui-hud-ftb1.md, "Tactical map").
	view_ = {facts_.at, hud::MapView{}.scale};
}

void Ftb1HudView::press(const hud::Buttons &buttons) {
	if (page_ == hud::Page::Map) {
		view_ = hud::ftb1MoveMap(view_, buttons, facts_.at, chosenAt_);
	}
}

void Ftb1HudView::step(const sim::State &state, const sim::Person *mate, const sim::Arsenal *arsenal, const sim::Story *story) {
	facts_.yaw = state.player.yaw;
	facts_.at = {state.player.position[0], state.player.position[2]};
	facts_.toMate.reset();
	if (mate != nullptr) {
		facts_.toMate = std::array<float, 2>{mate->position[0] - state.player.position[0], mate->position[2] - state.player.position[2]};
	}
	from_ = state.player.position;
	marks_.clear();
	// The game lists the first 15 marked places, 2 m above each (ui-hud-ftb1.md, "Which marks").
	constexpr std::size_t kMostMarks = 15;
	std::size_t listed = 0;
	for (const formats::Regions::Place &place : story != nullptr ? story->regions.places : std::vector<formats::Regions::Place>{}) {
		if (!place.marked || listed++ >= kMostMarks || std::ranges::contains(state.hidden, formats::nameHash(place.name))) {
			continue;
		}
		marks_.emplace_back(place.name, sim::Vector{place.position[0], place.position[1] + hud::kFtb1MarkAbove, place.position[2]});
	}
	// Those shown, by their variable if they have one; the first not done nor failed is the current one, as FTB1's objectives
	// have no variable that makes them active (ui-hud-ftb1.md, "Tactical map").
	facts_.objectives.clear();
	chosen_.clear();
	chosenAt_.reset();
	bool current = false;
	for (std::size_t i = 0; i < objectives_.size(); ++i) {
		const formats::ObjectiveName &objective = objectives_[i];
		if (objective.shownBy != 0 && sim::value(state, objective.shownBy) == 0) {
			continue;
		}
		const auto standing = story != nullptr && i < story->mission.objectives.size() ? std::optional(sim::standing(*story, state, i)) : std::nullopt;
		const bool open = standing != sim::Standing::Done && standing != sim::Standing::Failed;
		facts_.objectives.push_back({objective.name, objective.sub, open && !std::exchange(current, true)});
		if (facts_.objectives.back().current) {
			chosen_ = objective.areas;
			chosenAt_ = objective.at;
		}
	}
	facts_.player = {state.player.health, static_cast<int>(state.player.stance), false};
	facts_.mate.reset();
	if (mate != nullptr) {
		// Whether they go, after the player or where they were sent, rather than stay: as FTB2's (docs/re/ui-hud.md).
		const bool stays = mate->mind.stays && !mate->mind.sent && mate->mind.plants == 0;
		facts_.mate = hud::Ftb1Facts::Who{mate->health, 0, !stays};
	}
	facts_.ammo.reset();
	if (arsenal != nullptr && arsenal->weapon) {
		const int takes = arsenal->weapon->rounds;
		const sim::Gun &gun = state.player.gun;
		facts_.ammo = hud::Ftb1Facts::Ammo{gun.rounds, takes, hud::ftb1Magazines(gun.rounds, gun.reserve, takes)};
	}
}

void Ftb1HudView::release() {
	for (auto &[path, model] : models_) {
		model.drawable.reset();
	}
	pagesDrawn_.reset();
}

std::expected<void, render::Error> Ftb1HudView::prepare(render::Renderer &renderer) {
	release();
	for (auto &[path, model] : models_) {
		auto made = Drawable::make(renderer, model.asset);
		if (!made) {
			return std::unexpected(made.error());
		}
		model.drawable = std::move(*made);
	}
	auto pages = Drawable::make(renderer, pages_);
	if (!pages) {
		return std::unexpected(pages.error());
	}
	pagesDrawn_ = std::move(*pages);
	return {};
}

void Ftb1HudView::draw(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) {
	if (page_ == hud::Page::Map) {
		const hud::Ftb1Shown shown = hud::ftb1Map(facts_, view_);
		const std::span<const hud::Ftb1Piece> pieces(shown.pieces);
		drawPieces(pieces.first(shown.underMap), vertices, indices, batches);
		drawMapLines(vertices, indices, batches);
		drawPieces(pieces.subspan(shown.underMap), vertices, indices, batches);
		drawLines(shown.lines, vertices, indices, batches);
		return;
	}
	facts_.marks.clear();
	std::vector<std::array<float, 3>> places;
	for (const auto &mark : marks_) {
		places.push_back(mark.second);
	}
	for (const hud::Ftb1Slot &slot : hud::ftb1Slots(places, from_, facts_.yaw)) {
		const auto &[name, place] = marks_[slot.mark];
		const auto of = [&](std::size_t row) { return seen_[row] * place[0] + seen_[4 + row] * place[1] + seen_[8 + row] * place[2] + seen_[12 + row]; };
		const float w = of(3);
		if (w > 0) {
			const float away = std::hypot(place[0] - from_[0], place[1] - from_[1], place[2] - from_[2]);
			facts_.marks.push_back({name, away, {kWide / 2 * (1 + of(0) / w), kHigh / 2 * (1 + of(1) / w)}, slot.shown});
		}
	}
	const hud::Ftb1Shown shown = hud::ftb1Playing(facts_);
	drawPieces(shown.pieces, vertices, indices, batches);
	drawLines(shown.lines, vertices, indices, batches);
}

void Ftb1HudView::drawMapLines(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) const {
	const auto &at = facts_.at;
	const auto map = std::ranges::find_if(maps_, [&](const formats::LineMap &one) { return at[0] >= one.low[0] && at[1] >= one.low[1] && at[0] <= one.high[0] && at[1] <= one.high[1]; });
	if (map == maps_.end()) {
		return;
	}
	render::Batch batch;
	batch.first = static_cast<std::uint32_t>(indices.size());
	batch.material.blend = render::Blend::Mix;
	batch.material.writeDepth = false;
	batch.material.flat = true;
	// In twentieths of a pixel, as movies are.
	constexpr float kUnits = 20;
	for (const ui::Draw &draw : hud::drawMap(map->lines, view_, chosen_, hud::kFtb1Map)) {
		for (const ui::Vertex &v : draw.vertices) {
			indices.push_back(static_cast<std::uint32_t>(vertices.size()));
			vertices.push_back({{v.x / kUnits / kWide * 2 - 1, v.y / kUnits / kHigh * 2 - 1, 0}, draw.color, {}});
		}
	}
	batch.count = static_cast<std::uint32_t>(indices.size()) - batch.first;
	if (batch.count > 0) {
		batches.push_back(batch);
	}
}

void Ftb1HudView::drawPieces(std::span<const hud::Ftb1Piece> pieces, std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) const {
	for (const hud::Ftb1Piece &piece : pieces) {
		const auto found = models_.find(std::pair{piece.path, piece.texture});
		if (found == models_.end() || !found->second.drawable) {
			continue;
		}
		const Model &model = found->second;
		const auto base = static_cast<std::uint32_t>(vertices.size());
		float left = 0;
		if (!model.drawable->vertices.empty()) {
			left = std::ranges::min(model.drawable->vertices, {}, [](const render::Vertex &v) { return v.position[0]; }).position[0];
		}
		// Where it is in the scene, or where a pixel is.
		std::array<float, 2> origin{model.place[12] + piece.shift[0], model.place[13] + piece.shift[1]};
		if (piece.at) {
			const float far = kEye - model.place[14];
			origin = {((*piece.at)[0] / (kWide / 2) - 1) * far / kAcross, (1 - (*piece.at)[1] / (kHigh / 2)) * far / kUpward};
		}
		const float c = std::cos(piece.turn), s = std::sin(piece.turn);
		for (render::Vertex v : model.drawable->vertices) {
			const float x = left + (v.position[0] - left) * piece.across, y = v.position[1];
			const auto [cx, cy] = clip(c * x - s * y + origin[0], s * x + c * y + origin[1], v.position[2] + model.place[14]);
			v.position = {cx, cy, 0};
			v.color = piece.color.value_or(v.color);
			vertices.push_back(v);
		}
		const auto first = static_cast<std::uint32_t>(indices.size());
		for (const std::uint32_t index : model.asset.model.indices) {
			indices.push_back(base + index);
		}
		for (render::Batch batch : model.drawable->batches) {
			batch.first += first;
			batch.material.flat = true;
			batch.material.writeDepth = false;
			batch.material.fogged = false;
			batch.material.hideClockwise = false;
			batches.push_back(batch);
		}
	}
}

void Ftb1HudView::drawLines(std::span<const hud::Ftb1Line> lines, std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) const {
	if (!pagesDrawn_) {
		return;
	}
	const auto letters = pagesDrawn_->textures.find(font_.textures[0]);
	const auto picture = pages_.textures.find(font_.textures[0]);
	if (letters == pagesDrawn_->textures.end() || picture == pages_.textures.end()) {
		return;
	}
	const float wide = static_cast<float>(picture->second.picture.width), high = static_cast<float>(picture->second.picture.height);
	render::Batch batch;
	batch.first = static_cast<std::uint32_t>(indices.size());
	batch.material.texture = &letters->second;
	batch.material.blend = render::Blend::Mix;
	batch.material.writeDepth = false;
	batch.material.flat = true;
	for (const hud::Ftb1Line &line : lines) {
		float atX = 0, top = 0;
		if (line.at) {
			atX = (*line.at)[0];
			top = (*line.at)[1];
		} else if (const auto place = places_.find(line.path); place != places_.end()) {
			const auto [nx, ny] = clip(place->second[12], place->second[13], place->second[14]);
			atX = (nx + 1) * kWide / 2;
			top = (ny + 1) * kHigh / 2 - kAbove;
		} else {
			continue;
		}
		if (line.centred) {
			float across = 0;
			for (const char c : line.text) {
				if (const auto found = font_.glyphs.find(static_cast<std::uint8_t>(c)); found != font_.glyphs.end() && found->second.texture == 0) {
					across += static_cast<float>(found->second.width + font_.spacing);
				}
			}
			atX -= (across - static_cast<float>(font_.spacing)) * kTexel / 2;
		}
		float pen = 0;  // in texels
		for (const char c : line.text) {
			const auto found = font_.glyphs.find(static_cast<std::uint8_t>(c));
			if (found == font_.glyphs.end() || found->second.texture != 0) {
				continue;
			}
			const formats::FontGlyph &glyph = found->second;
			// The game puts each glyph on a whole pixel.
			const float x0 = std::floor(atX + pen * kTexel), x1 = x0 + static_cast<float>(glyph.width) * kTexel;
			const float y0 = std::floor(top), y1 = y0 + static_cast<float>(glyph.height()) * kTexel;
			pen += static_cast<float>(glyph.width + font_.spacing);
			const float u0 = static_cast<float>(glyph.x) / wide, u1 = static_cast<float>(glyph.x + glyph.width) / wide;
			const float v0 = (high + static_cast<float>(glyph.atTop)) / high, v1 = (high + static_cast<float>(glyph.pastBottom)) / high;
			const auto at = static_cast<std::uint32_t>(vertices.size());
			const auto toClip = [&](float x, float y) { return std::array<float, 3>{x / kWide * 2 - 1, y / kHigh * 2 - 1, 0}; };
			vertices.push_back({toClip(x0, y0), line.color, {u0, v0}});
			vertices.push_back({toClip(x1, y0), line.color, {u1, v0}});
			vertices.push_back({toClip(x1, y1), line.color, {u1, v1}});
			vertices.push_back({toClip(x0, y1), line.color, {u0, v1}});
			indices.insert(indices.end(), {at, at + 1, at + 2, at, at + 2, at + 3});
		}
	}
	batch.count = static_cast<std::uint32_t>(indices.size()) - batch.first;
	if (batch.count > 0) {
		batches.push_back(batch);
	}
}

}  // namespace socom::apps
