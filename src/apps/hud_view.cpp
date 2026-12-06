#include "hud_view.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "formats/hud_scene.h"
#include "formats/mesh.h"
#include "formats/names.h"
#include "sim/rules.h"

namespace socom::apps {

namespace {

using What = hud::Hud::Piece::What;

constexpr std::string_view kMovies = "PSP_GAME/USRDIR/RUN/FLASH.ZDB", kModels = "PSP_GAME/USRDIR/RUN/KEYSTONE.ZDB";
// Where the pieces are in the scene of the HUD. Some names are not known, only their hashes. docs/re/ui-hud.md
// The group of the reticle that rockets are aimed with, docs/re/ui-hud.md.
constexpr std::uint32_t kLauncherGroup = 0xC27AAAAB;
constexpr std::uint32_t kDialGroup = 0xE521309C, kPlayerSign = 0x9D1E069E, kMateSign = 0xFE851903, kDot = 0xCA825A56, kUp = 0xBA3DB7DD, kDown = 0x2702F26B, kLeft = 0xDB760438, kRight = 0x266F33F0;
constexpr std::uint32_t kMapCone = 0x7340144E;
// Texts of the pause menu, by the hashes of their key names.
constexpr std::array<std::uint32_t, 6> kWords{0xD654FC27, 0x89454A61, 0x47ECEE94, 0x6CD710EB, 0x9382A2FB, 0xC4964DF8};
// That the mission has failed; that a teammate is struck down, and that someone has to be taken out, for each who can be: by the hashes of their key names.
constexpr std::uint32_t kBinoculars = 0xB7252F71;
// What is offered: to restrain, to heal, to stab and to plant a charge (the game has words of its own for those three, these are ours), and to open and shut a door.
constexpr std::uint32_t kRestrainText = 0x5D720EE2, kHealText = 0xEECF5E9F, kStabText = 0x3CBE8A9E, kChargeText = 0x3589549D, kOpenDoor = 0x60F4D031, kShutDoor = 0xE771543F;
// Of objects whose record has no words, by the way they are used.
constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 7> kByWay{{{2, 0xE198E1AA}, {3, 0x1BBCAAF1}, {5, 0xC57037C9}, {6, 0xFA116CB9}, {7, 0x2C9FEE67}, {8, 0x3FA80912}, {9, 0x033D9C2C}}};
constexpr std::uint32_t kFailed = 0x7C03F1A4, kObjectiveDone = 0x14CA16F4, kObjectiveFailed = 0x894FC493;
// Of the team menu: its sides, and the orders in the order of Order.
constexpr std::array<std::uint32_t, 4> kSides{0x42E823E4, 0x7B46DC1C, 0xEC661835, 0x23A60958}, kPlaceSides{0x5D720EE2, 0xD51C07DD, 0x5C89E2A5, 0x1EBBBE6F}, kOrders{0x2F708A17, 0x2B26FC41, 0x301D1885, 0x3CACEB09};
constexpr float kTold = 3, kToldLeft = 85, kToldTop = 47;  // the time is ours
constexpr std::array<std::uint32_t, 4> kStruckDown{0x1B6027C3, 0x833E636D, 0xC3650A25, 0xF9BD596F}, kTakenOut{0x30296088, 0x501E9073, 0x552DD841, 0x5B10C481};
enum Word { kResume, kRestart, kAbort, kInvert, kOn, kOff };
constexpr std::array<std::string_view, 4> kStars{"button_objPrim.tif", "button_objSec.tif", "button_objPrimComp.tif", "button_objSecComp.tif"};
// The list of objectives beside the map, in pixels.
constexpr float kListLeft = 23, kListTop = 42, kListStep = 12, kStarLeft = 5, kStarSize = 16;
// How the game sees the scene: from so far along z, and scaled so.
constexpr float kEye = 298, kAcross = 1.571045f, kUpward = 2.7724f;

std::expected<std::vector<std::byte>, formats::Error> entryOf(vfs::Tree &tree, const std::string &file, std::string_view type) {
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

using Place = std::array<float, 2>;
const std::vector<formats::Regions::Place> kNoPlaces;

std::optional<Place> middle(const std::vector<Place> &places) {
	if (places.empty()) {
		return std::nullopt;
	}
	Place sum{};
	for (const Place &p : places) {
		sum = {sum[0] + p[0], sum[1] + p[1]};
	}
	const auto count = static_cast<float>(places.size());
	return Place{sum[0] / count, sum[1] / count};
}

}  // namespace

void HudView::openDrop(const assets::Armory &armory, DropPage::Kept kept) {
	if (!texts_ || drop_) {
		return;
	}
	dropSession_.emplace(screens_.library, &*texts_);
	dropState_ = {};
	leaving_ = false;
	drop_.emplace(armory, *texts_, std::move(kept));
	if (!dropSession_->open(dropState_, DropPage::kMovie)) {
		// Without its movie the drop is left at once, with nothing changed.
		dropped_ = drop_->loadout();
		drop_.reset();
	}
}

std::expected<std::unique_ptr<HudView>, std::string> HudView::open(cache::Store store, assets::Library &library, const std::string &level) {
	vfs::Tree &tree = library.tree();
	std::unique_ptr<HudView> out(new HudView());
	auto screens = assets::loadScreens(tree, store, std::string(kMovies));
	auto texts = assets::loadTexts(tree);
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
	out->madeUp_ = library.dynamic();
	for (const char *file : library.dynamic() ? std::vector{"DYNAMIC.ZDB"} : std::vector{"SP.ZDB", "SP1.ZDB", "SP2.ZDB"}) {
		const auto entry = entryOf(tree, directory + file, "MSNv");
		const auto signs = entry ? formats::parseCallsigns(*entry) : std::unexpected(entry.error());
		for (const formats::Callsign &one : signs ? *signs : std::vector<formats::Callsign>{}) {
			out->names_.emplace(one.type, std::string(out->texts_->find(one.text).value_or(std::string_view{})));
		}
		if (signs && !signs->empty()) {
			// The player is the first.
			out->playerType_ = signs->front().type;
		}
		if (!signs) {
			continue;
		}
		const auto areas = entryOf(tree, directory + file, "AIMm"), story = entryOf(tree, directory + file, "MSNd");
		auto maps = areas ? formats::parseLineMaps(*areas) : std::unexpected(areas.error());
		auto objectives = story ? formats::parseObjectiveTexts(*story) : std::unexpected(story.error());
		const auto mission = story ? formats::missionOf(*story) : std::unexpected(story.error());
		const auto cards = assets::loadMissions(tree);
		if (!maps || !objectives || !mission || !cards) {
			return std::unexpected((!maps ? maps.error() : !objectives ? objectives.error() : !mission ? mission.error() : cards.error()).message);
		}
		out->maps_ = std::move(*maps);
		out->objectives_ = std::move(*objectives);
		if (const auto card = std::ranges::find(*cards, *mission, &formats::MissionCard::mission); card != cards->end()) {
			out->mission_ = std::string(out->texts_->find(card->title).value_or(std::string_view{}));
		}
	}
	for (std::size_t i = 0; i < kWords.size(); ++i) {
		out->words_[i] = std::string(out->texts_->find(kWords[i]).value_or(std::string_view{}));
	}
	out->failed_ = std::string(out->texts_->find(kFailed).value_or(std::string_view{}));
	for (const auto &[hashes, into] : {std::pair{&kStruckDown, &out->down_}, std::pair{&kTakenOut, &out->lost_}}) {
		for (const std::uint32_t hash : *hashes) {
			// They begin with whom it is about.
			const std::string text(out->texts_->find(hash).value_or(std::string_view{}));
			into->emplace(text.substr(0, text.find(' ')), text);
		}
	}
	for (std::size_t i = 0; i < kSides.size(); ++i) {
		out->sides_[i] = std::string(out->texts_->find(kSides[i]).value_or(std::string_view{}));
		if (out->sides_[i].ends_with(':')) {
			out->sides_[i].pop_back();  // the only text there is of it
		}
		out->placeSides_[i] = std::string(out->texts_->find(kPlaceSides[i]).value_or(std::string_view{}));
		out->orders_[i] = std::string(out->texts_->find(kOrders[i]).value_or(std::string_view{}));
	}
	const auto entry = entryOf(tree, std::string(kModels), "ASST");
	const auto parts = entry ? formats::parseParts(*entry) : std::unexpected(entry.error());
	for (std::size_t i = 0; parts && i < kStars.size(); ++i) {
		auto star = textureOf(store, *entry, *parts, formats::nameHash(kStars[i]));
		if (!star) {
			return std::unexpected(star.error());
		}
		out->stars_[i] = static_cast<std::uint32_t>(out->screens_.textures.size());
		out->screens_.textures.push_back({std::move(star->picture), star->clamped});
	}
	const auto scene = parts ? formats::parseScene(*entry, *parts, formats::nameHash("HUD.mb")) : std::unexpected(parts.error());
	const auto entries = library.entries(std::string(kModels));
	if (!scene || !entries || entries->empty()) {
		return std::unexpected(!scene ? scene.error().message : !entries ? entries.error().message : std::string(kModels) + ": no models");
	}
	const std::uint32_t compass = formats::nameHash("compass"), reticule = formats::nameHash("reticule"), rifle = formats::nameHash("XM8_auto_burst"), tacmap = formats::nameHash("tacmap");
	const std::vector<std::pair<What, std::vector<std::uint32_t>>> wanted{
		{What::Dial, {compass, kDialGroup, formats::nameHash("plate")}}, {What::View, {compass, formats::nameHash("player")}}, {What::Player, {compass, kDialGroup, kPlayerSign}}, {What::Mate, {compass, kDialGroup, kMateSign}},
		{What::Dot, {reticule, rifle, kDot}}, {What::Up, {reticule, rifle, kUp}}, {What::Down, {reticule, rifle, kDown}},
		{What::Left, {reticule, rifle, kLeft}}, {What::Right, {reticule, rifle, kRight}}, {What::Launcher, {reticule, kLauncherGroup}},
		{What::MapView, {tacmap, kMapCone}}, {What::MapPlayer, {tacmap, kPlayerSign}}, {What::MapMate, {tacmap, kMateSign}}};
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
		if (what == What::Mate || what == What::MapMate) {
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

std::optional<HudView::Choice> HudView::takeChoice() {
	const auto chosen = std::exchange(state_.chosen, std::nullopt);
	return chosen ? std::optional(static_cast<Choice>(*chosen)) : std::nullopt;
}

std::optional<HudView::Order> HudView::takeOrder() {
	const auto which = std::exchange(state_.ordered, std::nullopt);
	if (!which || *which < 0) {
		return std::nullopt;
	}
	// After those of the list come the sides up and down.
	const auto place = static_cast<std::size_t>(*which);
	if (place >= orders_.size() + 3) {
		deployed_ = place - orders_.size() - 3;
		told_ = deployed_ < state_.facts.carried.size() ? state_.facts.carried[deployed_] : std::string{};
		toldFor_ = kTold;
		return Order::Deploy;
	}
	told_ = place < orders_.size() ? orders_[place] : static_cast<Order>(*which) == Order::Plant ? state_.facts.sides.back() : sides_[std::min(place - orders_.size(), sides_.size() - 1)];
	toldFor_ = kTold;
	return static_cast<Order>(*which);
}

std::optional<std::array<float, 2>> objectivePlace(const sim::Story &story, const sim::State &state, std::size_t number, const formats::ObjectiveText &text) {
	constexpr std::uint32_t kTake = 2, kRestrain = 3, kKill = 11, kBeThere = 12;
	const auto people = [&](const std::vector<std::size_t> &groups) {
		std::vector<Place> places;
		for (const sim::Person &person : state.people) {
			if (person.health > 0 && !person.restrained && std::ranges::contains(groups, person.group)) {
				places.push_back({person.position[0], person.position[2]});
			}
		}
		return middle(places);
	};
	const auto &objectives = story.mission.objectives;
	for (const auto &set : number < objectives.size() ? std::span(objectives[number].sets) : std::span<const std::vector<std::size_t>>{}) {
		std::vector<Place> places;
		const auto add = [&](const std::optional<Place> &place) {
			if (place) {
				places.push_back(*place);
			}
		};
		for (const std::size_t one : set) {
			const formats::Mission::Task &task = story.mission.tasks[one];
			if (task.kind == kTake || task.kind == kRestrain) {
				add(people({task.group}));
			} else if (task.kind == kKill) {
				for (const std::size_t area : task.areas) {
					add(people(story.mission.areas[area].groups));
				}
			} else if (task.kind == kBeThere) {
				for (const std::uint32_t region : task.regions) {
					if (const auto *found = sim::regionOf(story, region); found != nullptr && found->map < story.regions.maps.size()) {
						const auto &low = story.regions.maps[found->map].low;
						const auto along = [&](std::size_t k, std::size_t axis) {
							return low[axis] + (static_cast<float>(found->first[k]) + static_cast<float>(found->across[k]) / 2) * formats::Regions::kCell;
						};
						places.push_back({along(0, 0), along(1, 2)});
					}
				}
			}
		}
		// Of things, the first that still has to be done.
		for (const std::size_t one : places.empty() ? set : std::vector<std::size_t>{}) {
			const formats::Mission::Task &task = story.mission.tasks[one];
			const auto node = story.places.find(task.node);
			if (task.node != 0 && node != story.places.end() && state.scripts.variables.contains(task.variable) && sim::value(state, task.variable) == 0) {
				places.push_back({node->second[0], node->second[2]});
				break;
			}
		}
		if (const auto place = middle(places)) {
			return place;
		}
	}
	return text.areas.empty() ? std::nullopt : std::optional(text.at);
}

std::uint32_t offerText(const sim::Story &story, const sim::State &state, const sim::Offer &offer) {
	const auto ofObject = [&](const formats::Usable &one) -> std::uint32_t {
		if (one.how == 0) {
			return sim::value(state, one.variable) == 0 ? kOpenDoor : kShutDoor;
		}
		if (one.text != 0) {
			return one.text;
		}
		const auto found = std::ranges::find(kByWay, one.how, &std::pair<std::uint32_t, std::uint32_t>::first);
		return found == kByWay.end() ? 0 : found->second;
	};
	switch (offer.act) {
	case sim::Act::Restrain: return kRestrainText;
	case sim::Act::Heal: return kHealText;
	case sim::Act::Stab: return kStabText;
	case sim::Act::Charge: return kChargeText;
	case sim::Act::Use: return offer.which < story.usables.size() ? ofObject(story.usables[offer.which]) : 0;
	case sim::Act::Intel:
		if (offer.which < story.mission.tasks.size()) {
			const auto object = std::ranges::find(story.usables, story.mission.tasks[offer.which].node, &formats::Usable::node);
			return object == story.usables.end() ? 0 : ofObject(*object);
		}
		return 0;
	case sim::Act::None:
	case sim::Act::Strike:
	case sim::Act::Photo:
	case sim::Act::Mine: return 0;
	}
	return 0;
}

std::expected<void, std::string> HudView::step(const sim::State &state, const Seen &seen) {
	const sim::Person *mate = seen.mate;
	const auto name = [&](std::uint32_t type) {
		const auto found = names_.find(type);
		return found == names_.end() ? std::string{} : found->second;
	};
	hud::Facts facts;
	// The movie is given at least a quarter, docs/re/ui-hud.md.
	constexpr float kLeastShown = 0.25f;
	const auto shown = [&](const sim::Concealment &of) { return std::max(of.shown, kLeastShown); };
	facts.player = {name(playerType_), state.player.health, static_cast<int>(state.player.stance), shown(state.player.concealment)};
	if (seen.arsenal != nullptr && seen.arsenal->weapon) {
		const sim::Gun &gun = state.player.gun;
		const auto stance = static_cast<std::size_t>(state.player.stance);
		facts.ammunition = std::to_string(gun.rounds) + "/" + std::to_string(gun.reserve);
		facts.fireMode = std::bit_width(gun.mode);  // 1 single, 3 bursts; 4 automatic is a guess
		facts.opened = gun.cone - sim::rules::kRestingCone * seen.arsenal->weapon->cones[std::min(stance, seen.arsenal->weapon->cones.size() - 1)].base;
	}
	const sim::Player &player = state.player;
	if (seen.arsenal != nullptr) {
		const auto said = [&](std::uint32_t hash) { return std::string(texts_->find(hash).value_or(std::string_view{})); };
		const auto gun = [&](const std::optional<formats::Firearm> &weapon, const sim::Gun &of) {
			return weapon ? hud::Item{said(weapon->text), std::to_string(of.rounds) + "/" + std::to_string(of.reserve), std::bit_width(of.mode), true} : hud::Item{};
		};
		const auto some = [&](std::uint32_t text, int count) { return count > 0 ? hud::Item{said(text), "x" + std::to_string(count), 0, true} : hud::Item{}; };
		facts.items = {gun(seen.arsenal->weapon, player.second ? player.other : player.gun), gun(seen.arsenal->second, player.second ? player.gun : player.other), some(seen.arsenal->grenades[0].text, player.grenades[0]),
					   some(seen.arsenal->grenades[1].text, player.grenades[1]), player.medkits == 0 && player.mines > 0 ? some(seen.arsenal->mineText, player.mines) : some(seen.arsenal->medkitText, player.medkits), hud::Item{said(kBinoculars), "", 0, true}};
		// The wheel's slots: Claymores are the square's, as a launcher is.
		facts.inHands = player.hands == sim::Hands::Mine ? 4 : static_cast<int>(player.hands);
		facts.launching = player.hands == sim::Hands::Launcher;
		facts.aimed = player.hands != sim::Hands::Mine;
		// docs/re/weapons.md: how many Claymores are left and what they are, none left too.
		if (player.hands == sim::Hands::Mine) {
			facts.ammunition = "x" + std::to_string(player.mines) + " " + said(seen.arsenal->mineText);
			facts.fireMode = 0;
		}
	}
	constexpr std::array<float, 4> kTimes{1, 4, 6, 8};
	facts.view = player.binoculars ? hud::View::Scopes : sim::zoomed(player) ? hud::View::Sight : player.gun.modeHeld >= sim::rules::kModeHeld && !player.chosen ? hud::View::Wheel : hud::View::Usual;
	facts.zoom = sim::zoomed(player) ? player.nearer : kTimes[std::min<std::size_t>(player.zoom, kTimes.size() - 1)];
	facts.photo = seen.photo;
	facts.strikes = state.called.strikes;
	facts.allStrikes = seen.strikes;
	facts.calling = state.called.held / sim::rules::kCalling;
	facts.drops = state.called.drops;
	facts.allDrops = seen.drops;
	facts.dropping = state.called.dropHeld / sim::rules::kCalling;
	facts.range = seen.range ? hud::inMetres(*seen.range) : std::string{};
	// Of a grenade, how many and what it is called.
	if (const bool second = player.hands == sim::Hands::OtherGrenade; second || player.hands == sim::Hands::Grenade) {
		const hud::Item &item = facts.items[second ? 3 : 2];
		facts.ammunition = item.there ? item.count + " " + item.name : facts.ammunition;
	}
	if (const std::uint32_t text = seen.story != nullptr && state.player.acting == sim::Act::None ? offerText(*seen.story, state, seen.offer) : 0; text != 0) {
		if (const auto words = texts_->find(text)) {
			facts.actions[0] = "{Sq} " + std::string(*words);
		}
	}
	facts.at = {state.player.position[0], state.player.position[2]};
	facts.mission = mission_;
	// What it is about stays while it is open.
	facts.plants = state_.page == hud::Page::Team ? state_.facts.plants : seen.plants;
	facts.sides = facts.plants ? placeSides_ : sides_;
	// What the teammate has not thrown yet, as it opened.
	if (state_.page == hud::Page::Team) {
		facts.carried = state_.facts.carried;
	} else if (const auto found = seen.arsenal != nullptr && seen.mate != nullptr ? seen.arsenal->bodies.find(seen.mate->type) : decltype(seen.arsenal->bodies.end()){}; seen.arsenal != nullptr && seen.mate != nullptr && found != seen.arsenal->bodies.end()) {
		const sim::Arsenal::Body *body = &found->second;
		for (std::size_t i = 0; i < body->throws.size(); ++i) {
			const auto thrown = seen.arsenal->carried.find(body->throws[i]);
			if ((seen.mate->deployed >> i & 1) == 0 && thrown != seen.arsenal->carried.end()) {
				facts.carried.push_back(std::string(texts_->find(thrown->second.text).value_or(std::string_view{})));
			}
		}
	}
	// A launcher shows one in it and how many more.
	if (player.hands == sim::Hands::Launcher && player.rockets > 0) {
		facts.ammunition = "1/" + std::to_string(player.rockets - 1);
	}
	if (const auto words = facts.plants ? texts_->find(state_.page == hud::Page::Team ? placeText_ : seen.placeText) : std::nullopt) {
		facts.sides.back() = std::string(*words);
	}
	placeText_ = state_.page == hud::Page::Team ? placeText_ : seen.placeText;
	facts.orders.assign(orders_.begin(), orders_.end());
	// In the order of Choice.
	facts.choices = {words_[kResume], words_[kRestart], words_[kAbort], words_[kInvert] + ": " + words_[seen.inverted ? kOn : kOff]};
	for (std::size_t i = 0; i < std::min(objectives_.size(), seen.objectives.size()); ++i) {
		if (seen.objectives[i] == sim::Standing::Waiting) {
			continue;
		}
		const auto text = [&](std::uint32_t hash) { return std::string(texts_->find(hash).value_or(std::string_view{})); };
		facts.objectives.push_back({text(objectives_[i].title), text(objectives_[i].description), objectives_[i].secondary || (madeUp_ && seen.story != nullptr && i < seen.story->mission.objectives.size() && !seen.story->mission.objectives[i].primary), seen.objectives[i] == sim::Standing::Done, objectives_[i].areas,
									seen.story != nullptr ? objectivePlace(*seen.story, state, i, objectives_[i]) : std::nullopt});
	}
	path_ = seen.path;
	dazzle_ = state.player.dazzle;
	marks_.clear();
	from_ = state.player.position;
	for (const formats::Regions::Place &place : seen.story != nullptr ? seen.story->regions.places : kNoPlaces) {
		if (place.marked && !std::ranges::contains(state.hidden, formats::nameHash(place.name))) {
			marks_.emplace_back(place.name, place.position);
		}
	}
	facts.over = seen.over;
	facts.yaw = state.player.yaw;
	if (mate != nullptr) {
		// Their icon is whether they go, after the player or where they were sent, rather than stay.
		const bool away = mate->mind.stays && !mate->mind.sent && mate->mind.plants == 0;
		facts.mate = {name(mate->type), mate->health, away ? 0 : 1, shown(mate->concealment)};
		facts.toMate = {mate->position[0] - state.player.position[0], mate->position[2] - state.player.position[2]};
	}
	// The drop's armory has the buttons, and is all that is drawn.
	auto drawn = hud_->step(state_, facts, drop_ ? hud::Buttons{} : seen.buttons);
	if (!drawn) {
		return std::unexpected(drawn.error().message);
	}
	draws_ = std::move(*drawn);
	++steps_;
	if (drop_ && dropSession_) {
		std::uint32_t pressed = seen.buttons.pressed;
		const bool asking = std::ranges::any_of(dropState_.open, &ui::OpenMovie::popup);
		// Circle where nothing is being chosen asks whether to leave, which the program does, docs/re/ui-missions.md.
		if (!asking && (pressed & ui::kCircle) != 0 && drop_->leaves() && dropSession_->askYesNo(dropState_, DropPage::kLeave)) {
			pressed &= ~std::uint32_t{ui::kCircle};
			leaving_ = true;
		}
		auto over = dropSession_->step(dropState_, pressed, *drop_);
		if (!over) {
			return std::unexpected(over.error().message);
		}
		draws_ = std::move(*over);
		if (const auto yes = leaving_ ? ui::Session::answered(dropState_) : std::nullopt) {
			leaving_ = false;
			if (*yes) {
				dropSession_->close(dropState_, DropPage::kMovie);
			}
		}
		if (std::ranges::none_of(dropState_.open, [](const ui::OpenMovie &one) { return one.hash == DropPage::kMovie && !one.closing; })) {
			dropped_ = drop_->loadout();
			drop_.reset();
			dropState_ = {};
		}
	}
	scene_ = state.scene.script != 0;
	if (state_.page == hud::Page::Playing || state_.page == hud::Page::Team) {
		std::vector<hud::Message> said;
		const auto say = [&](const std::map<std::string, std::string> &of, const std::string &whom) {
			if (const auto found = of.find(whom); found != of.end()) {
				said.push_back({found->second});
			}
		};
		const bool down = state.mateDown > 0, failed = sim::failed(state).has_value();
		if (down && !wasDown_) {
			say(down_, facts.mate.name);
		}
		for (const sim::Told &told : state.told) {
			said.push_back({hud::withNumbers(texts_->find(told.text).value_or(std::string_view{}), told.numbers), 0, told.seconds, told.top});
		}
		// That of an objective is told by a script, with why.
		if (failed && !hadFailed_ && state.failure != sim::Failure::Objective) {
			said.push_back({failed_});
			if (state.failure == sim::Failure::Player) {
				say(lost_, facts.player.name);
			} else if (state.failure == sim::Failure::Teammate) {
				say(lost_, facts.mate.name);
			}
		}
		for (std::size_t i = 0; i < std::min(objectives_.size(), seen.objectives.size()); ++i) {
			const sim::Standing now = seen.objectives[i];
			if (i < before_.size() && now != before_[i] && (now == sim::Standing::Done || now == sim::Standing::Failed)) {
				for (const std::uint32_t hash : {now == sim::Standing::Done ? kObjectiveDone : kObjectiveFailed, objectives_[i].title}) {
					said.push_back({std::string(texts_->find(hash).value_or(std::string_view{}))});
				}
			}
		}
		before_.assign(seen.objectives.begin(), seen.objectives.end());
		wasDown_ = down;
		hadFailed_ = failed;
		hud::pass(messages_, sim::rules::kStep, said);
	}
	toldFor_ = std::max(toldFor_ - sim::rules::kStep, 0.0f);
	return {};
}

void HudView::release() {
	screen_.reset();
	dropModels_.forget();
	renderer_ = nullptr;
	for (auto &[what, model] : models_) {
		model.drawable.reset();
	}
	for (std::vector<Model> &parts : pictures_) {
		for (Model &model : parts) {
			model.drawable.reset();
		}
	}
}

std::expected<void, render::Error> HudView::prepare(render::Renderer &renderer) {
	release();
	renderer_ = &renderer;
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
	for (std::vector<Model> &parts : pictures_) {
		for (Model &model : parts) {
			auto made = Drawable::make(renderer, model.asset);
			if (!made) {
				return std::unexpected(made.error());
			}
			model.drawable = std::move(*made);
		}
	}
	return {};
}

namespace {

// Halfway between the lowest and highest of a model, in its own space.
float middle(const assets::Asset &asset) {
	float low = 0, high = 0;
	bool any = false;
	for (const assets::Piece &piece : asset.pieces) {
		for (const formats::DrawList &list : piece.mesh.lists) {
			for (std::size_t k = 0; k < list.count; ++k) {
				const float y = formats::position(piece.object, list, k)[1];
				low = any ? std::min(low, y) : y;
				high = any ? std::max(high, y) : y;
				any = true;
			}
		}
	}
	return (low + high) / 2;
}

}  // namespace

void HudView::picture(assets::Library &library, const std::string &level, const sim::Arsenal &arsenal) {
	library_ = &library;
	level_ = level;
	const std::array<std::uint32_t, 6> texts{arsenal.weapon ? arsenal.weapon->text : 0, arsenal.second ? arsenal.second->text : 0, arsenal.grenades[0].text, arsenal.grenades[1].text, arsenal.medkitText != 0 ? arsenal.medkitText : arsenal.mineText, kBinoculars};
	for (std::size_t i = 0; i < texts.size(); ++i) {
		pictures_[i].clear();
		if (auto parts = texts[i] != 0 ? library.pictured(level, texts[i]) : std::unexpected(assets::Error{})) {
			for (assets::Library::Pictured &part : *parts) {
				// The game draws a Claymore in the middle of its slot (pictures, docs/re/weapons.md); its model stands on its origin.
				if (i == 4 && texts[i] == arsenal.mineText) {
					part.place[13] -= middle(part.asset);
				}
				pictures_[i].push_back({std::move(part.asset), part.place, {}});
			}
		}
	}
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
	const bool map = state_.page == hud::Page::Map;
	const auto flatDraws = [&](const std::vector<ui::Draw> &draws) {
		const render::Scene scene = screen_->scene(draws);
		append(scene.vertices, scene.indices, scene.batches);
	};
	// What is said stays on the screen while a scene is on, and nothing else.
	if (scene_ && state_.page == hud::Page::Playing) {
		flatDraws(hud::drawMessages(screens_.library, messages_));
		return;
	}
	if (map) {
		flatDraws(draws_);
		std::vector<ui::Draw> more;
		for (const formats::LineMap &one : maps_) {
			const auto &at = state_.facts.at;
			if (at[0] >= one.low[0] && at[1] >= one.low[1] && at[0] <= one.high[0] && at[1] <= one.high[1]) {
				const bool any = state_.selected >= 0 && static_cast<std::size_t>(state_.selected) < state_.facts.objectives.size();
				more = hud::drawMap(one.lines, state_.map, any ? std::span<const std::uint32_t>(state_.facts.objectives[static_cast<std::size_t>(state_.selected)].areas) : std::span<const std::uint32_t>{});
				break;
			}
		}
		for (std::size_t i = 0; i < state_.facts.objectives.size(); ++i) {
			const hud::Objective &objective = state_.facts.objectives[i];
			const float y = kListTop + kListStep * static_cast<float>(i), left = kStarLeft * 20, right = left + kStarSize * 20, top = (y - kStarSize + 4) * 20, bottom = top + kStarSize * 20;
			ui::Draw star{stars_[(objective.secondary ? 1u : 0u) + (objective.done ? 2u : 0u)], {255, 255, 255, 255}, {}};
			for (const ui::Vertex &v : {ui::Vertex{left, top, 0, 0}, {right, top, 1, 0}, {right, bottom, 1, 1}, {left, top, 0, 0}, {right, bottom, 1, 1}, {left, bottom, 0, 1}}) {
				star.vertices.push_back(v);
			}
			more.push_back(std::move(star));
			const bool selected = static_cast<int>(i) == state_.selected;
			more.push_back(hud::drawText(screens_.library, 0, kListLeft, y, objective.title, selected ? formats::Color{0x50, 0xC8, 0x50, 255} : formats::Color{255, 255, 255, 255}));
		}
		flatDraws(more);
	}
	for (const hud::Hud::Piece &piece : hud::Hud::pieces(state_)) {
		const auto found = models_.find(piece.what);
		if (found == models_.end() || !found->second.drawable) {
			continue;
		}
		const Model &model = found->second;
		std::vector<render::Vertex> flat = model.drawable->vertices;
		// Where it is in the scene, or where a pixel is.
		std::array<float, 2> base{model.place[12] + piece.shift[0], model.place[13] + piece.shift[1]};
		if (piece.at) {
			base = {((*piece.at)[0] / 240 - 1) * kEye / kAcross, (1 - (*piece.at)[1] / 136) * kEye / kUpward};
		}
		const float c = std::cos(piece.turn), s = std::sin(piece.turn);
		for (render::Vertex &v : flat) {
			const float x = piece.scale * (c * v.position[0] - s * v.position[1]) + base[0], y = piece.scale * (s * v.position[0] + c * v.position[1]) + base[1];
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
	// Under the HUD, which stays to be read.
	if ((state_.page == hud::Page::Playing || state_.page == hud::Page::Team) && dazzle_ > 0) {
		flatDraws({hud::drawWhite(dazzle_)});
	}
	if (!map) {
		flatDraws(draws_);
	}
	// The models of the items in the supply drop's armory, as in the lobby's.
	if (drop_ && library_ != nullptr && renderer_ != nullptr) {
		if (!dropModels_.of(level_, drop_->loadout())) {
			dropModels_.load(*library_, level_, drop_->armory(), drop_->loadout(), *renderer_);
		}
		const Screen::Models drawn = dropModels_.draw(drop_->turning(), static_cast<double>(steps_) / 60);
		append(drawn.vertices, drawn.indices, drawn.batches);
	}
	for (const hud::Hud::Picture &picture : map ? std::vector<hud::Hud::Picture>{} : hud::Hud::pictures(state_)) {
		for (const Model &model : pictures_[picture.item]) {
			if (!model.drawable) {
				continue;
			}
			std::vector<render::Vertex> flat = model.drawable->vertices;
			for (render::Vertex &v : flat) {
				std::array<float, 3> at{};
				for (std::size_t k = 0; k < 3; ++k) {
					at[k] = picture.at[k] + picture.scale * (v.position[0] * model.place[k] + v.position[1] * model.place[4 + k] + v.position[2] * model.place[8 + k] + model.place[12 + k]);
				}
				const float far = std::max(-at[2], 1.0f);
				// Not lit.
				v.position = {at[0] * kAcross / far, -at[1] * kUpward / far, 0};
				v.color = {255, 255, 255, 255};
			}
			// Nothing is behind anything else there, so what faces away is left out here.
			std::vector<std::uint32_t> seen;
			std::vector<render::Batch> drawn = model.drawable->batches;
			const std::vector<std::uint32_t> &order = model.asset.model.indices;
			for (render::Batch &batch : drawn) {
				const auto first = static_cast<std::uint32_t>(seen.size());
				for (std::size_t i = batch.first; i + 2 < batch.first + batch.count && i + 2 < order.size(); i += 3) {
					const auto &p = flat[order[i]].position, &q = flat[order[i + 1]].position, &r = flat[order[i + 2]].position;
					if (!batch.material.hideClockwise || (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]) < 0) {
						seen.insert(seen.end(), order.begin() + static_cast<std::ptrdiff_t>(i), order.begin() + static_cast<std::ptrdiff_t>(i) + 3);
					}
				}
				batch.first = first;
				batch.count = static_cast<std::uint32_t>(seen.size()) - first;
				batch.material.flat = true;
				batch.material.writeDepth = false;
				batch.material.fogged = false;
				batch.material.hideClockwise = false;
			}
			append(flat, seen, drawn);
		}
	}
	if (state_.page == hud::Page::Playing || state_.page == hud::Page::Team) {
		if (toldFor_ > 0) {
			flatDraws({hud::drawText(screens_.library, 0, kToldLeft, kToldTop, told_, formats::Color{0xFE, 0xFE, 0x7F, 249})});
		}
		for (const auto &[name, place] : marks_) {
			const auto of = [&](std::size_t row) { return seen_[row] * place[0] + seen_[4 + row] * place[1] + seen_[8 + row] * place[2] + seen_[12 + row]; };
			const float w = of(3);
			if (w > 1) {
				const float away = std::hypot(place[0] - from_[0], place[1] - from_[1], place[2] - from_[2]);
				flatDraws(hud::drawMark(screens_.library, name, away, 240 * (1 + of(0) / w), 136 * (1 + of(1) / w)));
			}
		}
		for (std::size_t i = 0; i < path_.size(); ++i) {
			const auto of = [&](std::size_t row) { return seen_[row] * path_[i][0] + seen_[4 + row] * path_[i][1] + seen_[8 + row] * path_[i][2] + seen_[12 + row]; };
			if (const float w = of(3); w > 1) {
				flatDraws({hud::drawStep(240 * (1 + of(0) / w), 136 * (1 + of(1) / w), w, static_cast<float>(i) / static_cast<float>(path_.size()), i + 1 == path_.size())});
			}
		}
		flatDraws(hud::drawMessages(screens_.library, messages_));
	}
}

}  // namespace socom::apps
