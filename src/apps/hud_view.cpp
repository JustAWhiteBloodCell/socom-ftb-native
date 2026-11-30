#include "hud_view.h"

#include <algorithm>
#include <cmath>

#include "formats/hud_scene.h"
#include "formats/names.h"

namespace socom::apps {

namespace {

using What = hud::Hud::Piece::What;

constexpr std::string_view kMovies = "PSP_GAME/USRDIR/RUN/FLASH.ZDB", kModels = "PSP_GAME/USRDIR/RUN/KEYSTONE.ZDB";
// Where the pieces are in the scene of the HUD. Some names are not known, only their hashes. docs/re/ui-hud.md
constexpr std::uint32_t kDialGroup = 0xE521309C, kPlayerSign = 0x9D1E069E, kMateSign = 0xFE851903, kDot = 0xCA825A56, kUp = 0xBA3DB7DD, kDown = 0x2702F26B, kLeft = 0xDB760438, kRight = 0x266F33F0;
// How the game sees the scene: from so far along z, and scaled so.
constexpr float kEye = 298, kAcross = 1.571045f, kUpward = 2.7724f;

std::expected<std::vector<std::byte>, formats::Error> entryOf(vfs::IsoTree &tree, const std::string &file, std::string_view type) {
	const vfs::Entry *found = tree.find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(formats::Error{disc::ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	formats::FileSource source(tree, *found);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error());
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == type) {
			return zdb->load(entry);
		}
	}
	return std::unexpected(formats::Error{disc::ErrorCode::OutOfRange, file + ": no " + std::string(type) + " entry"});
}

std::expected<assets::Texture, std::string> textureOf(cache::Store &store, std::span<const std::byte> entry, const std::vector<formats::Part> &parts, std::uint32_t hash) {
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
	return std::unexpected("a texture of the HUD is missing");
}

}  // namespace

std::expected<std::unique_ptr<HudView>, std::string> HudView::open(const std::string &image, cache::Store store, assets::Library &library, const std::string &level) {
	auto disc = disc::openDisc(image);
	auto tree = disc ? vfs::IsoTree::open(std::move(*disc)) : std::unexpected(disc.error());
	if (!tree) {
		return std::unexpected(tree.error().message);
	}
	std::unique_ptr<HudView> out(new HudView());
	auto screens = assets::loadScreens(*tree, store, std::string(kMovies));
	auto texts = assets::loadTexts(*tree);
	if (!screens || !texts) {
		return std::unexpected((!screens ? screens.error() : texts.error()).message);
	}
	out->screens_ = std::move(*screens);
	out->texts_ = std::move(*texts);
	auto made = hud::Hud::make(out->screens_.library, &*out->texts_);
	if (!made) {
		return std::unexpected(made.error().message);
	}
	out->hud_ = std::move(*made);
	const std::string directory = level.substr(0, level.rfind('/') + 1);
	for (const char *file : {"SP.ZDB", "SP1.ZDB", "SP2.ZDB"}) {
		const auto entry = entryOf(*tree, directory + file, "MSNv");
		const auto signs = entry ? formats::parseCallsigns(*entry) : std::unexpected(entry.error());
		for (const formats::Callsign &one : signs ? *signs : std::vector<formats::Callsign>{}) {
			out->names_.emplace(one.type, std::string(out->texts_->find(one.text).value_or(std::string_view{})));
		}
		if (signs && !signs->empty()) {
			// The player is the first.
			out->playerType_ = signs->front().type;
		}
	}
	const auto entry = entryOf(*tree, std::string(kModels), "ASST");
	const auto parts = entry ? formats::parseParts(*entry) : std::unexpected(entry.error());
	const auto scene = parts ? formats::parseScene(*entry, *parts, formats::nameHash("HUD.mb")) : std::unexpected(parts.error());
	const auto entries = library.entries(std::string(kModels));
	if (!scene || !entries || entries->empty()) {
		return std::unexpected(!scene ? scene.error().message : !entries ? entries.error().message : std::string(kModels) + ": no models");
	}
	const std::uint32_t compass = formats::nameHash("compass"), reticule = formats::nameHash("reticule"), rifle = formats::nameHash("XM8_auto_burst");
	const std::vector<std::pair<What, std::vector<std::uint32_t>>> wanted{
		{What::Dial, {compass, kDialGroup, formats::nameHash("plate")}}, {What::View, {compass, formats::nameHash("player")}}, {What::Player, {compass, kDialGroup, kPlayerSign}}, {What::Mate, {compass, kDialGroup, kMateSign}},
		{What::Dot, {reticule, rifle, kDot}}, {What::Up, {reticule, rifle, kUp}}, {What::Down, {reticule, rifle, kDown}},
		{What::Left, {reticule, rifle, kLeft}}, {What::Right, {reticule, rifle, kRight}}};
	for (const auto &[what, path] : wanted) {
		const formats::SceneNode *node = formats::findNode(*scene, path);
		if (node == nullptr || node->meshes.empty()) {
			return std::unexpected(std::string(kModels) + ": a piece of the HUD is missing");
		}
		// For its textures. Its colors are lit, and these are not.
		auto asset = library.load(std::string(kModels), entries->front().index, node->meshes.front());
		if (!asset) {
			return std::unexpected(asset.error().message);
		}
		const auto mesh = asset->pieces.empty() ? std::unexpected(formats::Error{disc::ErrorCode::Corrupt, std::string(kModels) + ": a piece of the HUD"})
												: std::expected<formats::Mesh, formats::Error>(asset->pieces.front().mesh);
		if (!mesh) {
			return std::unexpected(mesh.error().message);
		}
		asset->model = {};
		convert::append(asset->model, asset->pieces.front().object, *mesh);
		if (what == What::Mate) {
			// The disc has the sign of an objective there, and the game another's.
			auto sign = textureOf(store, *entry, *parts, formats::nameHash("objective_bravo.tif"));
			if (!sign) {
				return std::unexpected(sign.error());
			}
			for (convert::Model::Batch &batch : asset->model.batches) {
				asset->textures.insert_or_assign(batch.material.texture, *sign);
			}
		}
		out->models_[what] = {std::move(*asset), node->place, {}};
	}
	return out;
}

std::expected<void, std::string> HudView::step(const sim::State &state, float push, const sim::Person *mate) {
	const auto name = [&](std::uint32_t type) {
		const auto found = names_.find(type);
		return found == names_.end() ? std::string{} : found->second;
	};
	hud::Facts facts;
	facts.player = {name(playerType_), state.player.health, static_cast<int>(state.player.stance), hud::kNotKnown};
	facts.push = push;
	facts.yaw = state.player.yaw;
	if (mate != nullptr) {
		// Others only stand yet.
		facts.mate = {name(mate->type), mate->health, 0, hud::kNotKnown};
		facts.toMate = {mate->position[0] - state.player.position[0], mate->position[2] - state.player.position[2]};
	}
	auto drawn = hud_->step(state_, facts);
	if (!drawn) {
		return std::unexpected(drawn.error().message);
	}
	draws_ = std::move(*drawn);
	return {};
}

void HudView::release() {
	screen_.reset();
	for (auto &[what, model] : models_) {
		model.drawable.reset();
	}
}

std::expected<void, render::Error> HudView::prepare(render::Renderer &renderer) {
	release();
	auto screen = Screen::make(renderer, screens_);
	if (!screen) {
		return std::unexpected(screen.error());
	}
	screen_ = std::move(*screen);
	for (auto &[what, model] : models_) {
		auto made = Drawable::make(renderer, model.asset);
		if (!made) {
			return std::unexpected(made.error());
		}
		model.drawable = std::move(*made);
	}
	return {};
}

void HudView::draw(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) {
	if (!screen_) {
		return;
	}
	const auto append = [&](std::span<const render::Vertex> more, std::span<const std::uint32_t> order, std::span<const render::Batch> drawn) {
		const auto base = static_cast<std::uint32_t>(vertices.size()), first = static_cast<std::uint32_t>(indices.size());
		vertices.insert(vertices.end(), more.begin(), more.end());
		for (const std::uint32_t index : order) {
			indices.push_back(base + index);
		}
		for (render::Batch batch : drawn) {
			batch.first += first;
			batches.push_back(batch);
		}
	};
	for (const hud::Hud::Piece &piece : hud::Hud::pieces(state_)) {
		const auto found = models_.find(piece.what);
		if (found == models_.end() || !found->second.drawable) {
			continue;
		}
		const Model &model = found->second;
		std::vector<render::Vertex> flat = model.drawable->vertices;
		const float c = std::cos(piece.turn), s = std::sin(piece.turn);
		for (render::Vertex &v : flat) {
			const float x = c * v.position[0] - s * v.position[1] + model.place[12] + piece.shift[0], y = s * v.position[0] + c * v.position[1] + model.place[13] + piece.shift[1];
			const float far = kEye - (v.position[2] + model.place[14]);
			v.position = {x * kAcross / far, -y * kUpward / far, 0};
			v.color = piece.color.value_or(v.color);
		}
		std::vector<render::Batch> drawn = model.drawable->batches;
		for (render::Batch &batch : drawn) {
			batch.material.flat = true;
			batch.material.writeDepth = false;
			batch.material.fogged = false;
			batch.material.hideClockwise = false;
		}
		append(flat, model.asset.model.indices, drawn);
	}
	const render::Scene scene = screen_->scene(draws_);
	append(scene.vertices, scene.indices, scene.batches);
}

}  // namespace socom::apps
