// What can be chosen for a mission, and buying it.
#include "../src/apps/armory.h"

#include <cmath>
#include <cstdio>
#include <string>

#include "../src/apps/armory_models.h"
#include "../src/apps/drop_page.h"
#include "../src/apps/team_soldier.h"
#include "../src/apps/menu.h"
#include "formats/names.h"
#include "movie_builder.h"

using namespace socom;
using apps::MenuProgram;
using Names = std::vector<std::uint32_t>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

constexpr std::uint32_t kPrimary = 0x2800149C, kSecondary = 0x5F916AFA, kMedkit = 0xB713A3C2, kThermal = 0x8081B02A;
enum : std::uint32_t { kRifle = 1, kDear, kFamed, kLauncher, kPistol, kMine, kBang, kSmoke, kGas, kEmpty, kTube, kQuiet, kScope, kLaser, kHidden, kSting, kRocket };

assets::Armory stock() {
	assets::Armory out;
	const auto add = [&](std::uint32_t name, std::uint32_t sort, std::size_t ammunition, std::uint32_t cost = 0, std::uint32_t influence = 0) {
		formats::Firearm one;
		one.name = name;
		one.text = 0xA0 + name;
		one.sort = sort;
		one.ammunition = ammunition;
		one.interval = 0.1f;
		one.magazines = 3;
		one.cost = cost;
		one.influence = influence;
		out.firearms.weapons.push_back(one);
		out.weapons.weapons.push_back({name, 0, sort, {}, one.text});
	};
	out.firearms.ammunition = {{0, 0.4f, 0, 0}, {0, 0, 0.7f, 110}, {0, 0, 0, 0, 5}, {0, 0, 0, 150, 4}, {0, 0.001f, 0.001f, 110, 2.5f}, {0, 0, 5, 150, 0, false, 1500}};
	add(kRifle, kPrimary, 0);
	add(kDear, kPrimary, 0, 100);
	add(kFamed, kPrimary, 0, 0, 200);
	add(kLauncher, kPrimary, 1);
	add(kPistol, kSecondary, 0);
	add(kMine, formats::kEquipment, 1);
	add(kMedkit, formats::kEquipment, 0);
	add(kBang, formats::kGrenade, 1);
	add(kSmoke, formats::kGrenade, 2);
	add(kGas, formats::kGrenade, 3);
	add(kSting, formats::kGrenade, 4);
	add(kRocket, formats::kEquipment, 5);
	out.firearms.attachments = {{kTube, formats::kLauncher, 0, 0, 0}, {kQuiet, formats::kBarrel, 50, 0, 0xB0}, {kScope, formats::kScope, 0, 0, 0}, {kLaser, formats::kLaser, 0, 0, 0},
		{kThermal, formats::kScope, 0, 0, 0}, {kEmpty, 0, 0, 0, 0xB1}, {kHidden, formats::kBarrel, 0, 400, 0}};
	for (const std::size_t on : {0u, 1u}) {
		for (std::size_t i = 0; i < out.firearms.attachments.size(); ++i) {
			out.weapons.weapons[on].points.push_back({i, {}});
		}
	}
	out.weapons.weapons[4].points.push_back({5, {}});
	return out;
}

assets::Loadout given() { return {{kRifle, kPistol, kMedkit, kBang, kSmoke, kQuiet, kScope, kEmpty}}; }

void testOffered() {
	const assets::Armory armory = stock();
	const auto all = [&](std::size_t place, std::int32_t influence = 0, const assets::Loadout &has = given()) { return apps::offered(armory, has, place, influence); };
	check(all(0) == Names{kRifle, kDear}, "what is of no use, or for others, is not offered");
	check(all(0, 199) == Names{kRifle, kDear} && all(0, 200) == Names{kRifle, kDear, kFamed}, "with influence");
	check(all(0, -1) == Names{}, "with less than none");
	check(all(1) == Names{kPistol}, "secondaries");
	check(all(2) == Names{kMedkit, kRocket}, "two sorts of grenades at most, and a rocket launcher");
	check(all(3) == Names{kBang, kGas, kSting, kRocket} && all(4) == Names{kSmoke, kGas, kSting, kRocket}, "each thing once");
	assets::Loadout bare = given();
	bare.items[3] = 0;
	check(all(2, 0, bare) == Names{kMedkit, kBang, kGas, kSting, kRocket}, "with one other");
	assets::Loadout armed = given();
	armed.items[2] = kRocket;
	check(all(3, 0, armed) == Names{kMedkit, kBang, kGas, kSting} && all(2, 0, armed) == Names{kMedkit, kRocket}, "one launcher at most");
	check(all(5) == Names{kEmpty, kQuiet} && all(5, 400) == Names{kEmpty, kQuiet, kHidden}, "for the first place of the primary");
	check(all(6) == Names{kEmpty, kScope}, "for the second");
	check(all(7) == Names{kEmpty}, "of the secondary");
	bare.items[0] = 99;
	check(all(5, 0, bare).empty() && all(8).empty() && all(99).empty(), "nowhere");
	for (const auto &[menus, place] : {std::pair{1u, 0u}, {2u, 1u}, {3u, 2u}, {4u, 3u}, {9u, 4u}, {5u, 5u}, {6u, 6u}, {7u, 7u}}) {
		check(apps::placeOf(menus) == place, "a place");
	}
	check(!apps::placeOf(0) && !apps::placeOf(10) && !apps::placeOf(11), "others are no places");
	check(apps::choiceOf(armory, kDear)->cost == 100 && apps::choiceOf(armory, kBang)->count == 3 && apps::choiceOf(armory, kQuiet)->cost == 50 && !apps::choiceOf(armory, 99), "what it is");
}

void testChanged() {
	const assets::Armory armory = stock();
	const assets::Loadout dear = apps::changed(armory, given(), 0, true, 0);
	check(dear == assets::Loadout{{kDear, kPistol, kMedkit, kBang, kSmoke, kEmpty, kEmpty, kEmpty}}, "another primary has nothing on it");
	check(apps::changed(armory, dear, 0, true, 0).items[0] == kRifle && apps::changed(armory, dear, 0, false, 0).items[0] == kRifle, "round");
	check(apps::changed(armory, given(), 1, true, 0) == given(), "the only one keeps what is on it");
	check(apps::changed(armory, given(), 5, true, 0).items[5] == kEmpty && apps::changed(armory, given(), 6, false, 0).items[6] == kEmpty, "attachments");
	check(apps::changed(armory, given(), 4, true, 0).items[4] == kGas, "equipment");
	assets::Loadout other = given();
	other.items[0] = kLauncher;
	check(apps::changed(armory, other, 0, false, 0).items[0] == kRifle, "from one that is not offered");
	check(apps::changed(armory, given(), 99, true, 0) == given(), "nowhere");
}

void testBuying() {
	const assets::Armory armory = stock();
	const formats::Program scripts;
	const std::vector<formats::MissionCard> cards{{formats::nameHash("One"), 7, 1, 1, 1, 1, 0, 0, {}}, {formats::nameHash("Two"), 7, 1, 1, 1, 1, 0, 0, {}}};
	const auto texts = formats::Texts::parse(built::texts({{0xA0 + kRifle, "RIFLE"}, {0xA0 + kDear, "DEAR"}, {0xB0, "QUIET"}, {0xB1, "NONE"}, {0x1BCDCB94, "COSTS "}, {0x23094FAC, "SHUT"}}));
	if (!texts) {
		return check(false, "texts");
	}
	assets::Team team;
	team[0] = given();
	team[1] = given();
	const std::map<std::uint32_t, assets::Team> teams{{formats::nameHash("One"), team}, {formats::nameHash("Two"), team}};
	MenuProgram program({&scripts, nullptr, &cards, &*texts, &teams, nullptr, &armory});
	apps::Campaign start;
	start.equity = 120;
	start.regions = {{formats::nameHash("One"), 1}, {formats::nameHash("Two"), 1}};
	program.resume(start);
	program.call("OpsMap_SetMission", "One 0");
	program.call("OpsMap_SetMission", "Two 1");
	program.call("OpsMap_SetNeighbor", "0 R 1");
	program.call("OpsMap_SetNeighbor", "1 L 0");
	const auto armoryText = [&](const char *what) { return ui::toText(*program.get(std::string("armory_") + what)); };
	const auto go = [&](double who, double place, double way) {
		program.set("valve_UiCharSet", who);
		program.set("valve_ArmorySelIdx", place);
		program.set("valve_ArmorySelDir", way);
		program.call("armory_UpdateArmory", "");
	};
	go(1, 1, 2);
	program.set("valve_DoNotResetArmory", 1.0);
	check(armoryText("primaryWeaponName") == "RIFLE" && armoryText("primCost").empty() && armoryText("statusPrim").empty() && program.items().empty(), "what the mission gives");
	go(1, 1, 1);
	check(armoryText("primaryWeaponName") == "DEAR" && armoryText("primCost") == "COSTS 100" && armoryText("statusPrim") == "SHUT" && armoryText("lockedString") == "SHUT" && armoryText("primAttachName1") == "NONE", "the next one");
	check(armoryText("currentItemCost") == "100" && armoryText("currentItemName") == "DEAR", "the one that is chosen");
	check(program.items().empty(), "what was not bought is not taken along");
	program.call("armory_Confirm", "2");
	check(program.get("game_playerCE") == ui::Value{120.0}, "nothing to buy there");
	program.call("armory_Confirm", "1");
	check(program.get("game_playerCE") == ui::Value{20.0} && armoryText("primCost").empty() && armoryText("statusPrim").empty() && armoryText("currentItemCost") == "0", "bought");
	check(program.items() == Names{kDear, kPistol, kMedkit, kBang, kSmoke, kEmpty, kEmpty, kEmpty}, "and taken along");
	// What the team screen's soldier wears: the player's as chosen, the others' as the mission gives.
	check(program.loadout(1) != nullptr && program.loadout(1)->items[0] == kDear, "the player wears what was bought");
	check(program.loadout(2) != nullptr && program.loadout(2)->items[0] != kDear && program.loadout(5) == nullptr, "the others what they have");
	program.call("armory_Confirm", "1");
	check(program.get("game_playerCE") == ui::Value{20.0}, "once");
	go(1, 5, 1);
	check(armoryText("primAttachCost1") == " COSTS 50", "too much");
	program.call("armory_Confirm", "5");
	check(program.get("game_playerCE") == ui::Value{20.0} && armoryText("statusAtt1") == "SHUT", "is not bought");
	go(1, 5, 0);
	go(2, 1, 1);
	go(2, 1, 2);
	check(armoryText("primaryWeaponName") == "RIFLE", "the others stay as they are");
	go(1, 1, 2);
	check(armoryText("primaryWeaponName") == "DEAR", "while it is not reset");
	for (const double place : {0.0, 10.0, 11.0, 12.0}) {
		go(1, place, 1);
	}
	go(1, 1, 3);
	check(program.undone().at("armory_UpdateArmory") == 6, "what is not done is told");
	program.call("OpsMap_GoRight", "");
	check(program.items().empty(), "for that mission only");
	program.call("OpsMap_GoLeft", "");
	apps::Campaign kept = program.campaign();
	check(kept.bought == std::set<std::uint32_t>{kDear} && kept.equity == 20, "stays");
	program.set("valve_DoNotResetArmory", 0.0);
	go(1, 1, 2);
	check(armoryText("primaryWeaponName") == "RIFLE" && program.items().empty(), "reset");
	go(1, 1, 1);
	check(armoryText("primaryWeaponName") == "DEAR" && armoryText("primCost").empty(), "what was bought costs nothing");
	// The node of more info: an item goes to it, and back to its own; the words come in one, or apart.
	check(program.shown() && !program.shown()->help, "no more info");
	const auto undone = program.undone().size();
	program.call("armory_Attach3DNode", "2 3DNodeHelp");
	check(program.shown()->help == 1, "the secondary's more info");
	program.call("armory_Attach3DNode 2 3DNodeSec", "");
	check(!program.shown()->help && program.undone().size() == undone, "and back, nothing left undone");
	// Whom the team screens draw: the player, the teammate, two after gv_Sidekick, and the three to choose from, one after their number.
	check(!program.soldier(), "nobody yet");
	program.call("teamsummary_RenderPlayer", "");
	check(program.soldier() == 1, "the player");
	program.set("valve_gv_Sidekick", 1.0);
	check(program.sidekick() == 1, "Wraith");
	program.set("valve_gv_Sidekick", 0.0);
	check(program.sidekick() == 0, "Lonestar goes into the mission");
	program.set("valve_gv_Sidekick", 7.0);
	check(program.sidekick() == 1, "no such teammate: Wraith");
	program.set("valve_gv_Sidekick", 1.0);
	program.call("teamsummary_RenderBuddy", "");
	check(program.soldier() == 3, "the teammate");
	program.call("teamsummary_RenderBuddy3", "");
	check(program.soldier() == 4, "one to choose");
	program.call("teamsummary_RenderBuddy1", "");
	check(program.soldier() == 2, "another");
	program.call("teamsummary_RenderBuddy4", "");
	check(program.soldier() == 2 && program.undone().contains("teamsummary_RenderBuddy4"), "not one who is not there");
	program.resume(kept);
	check(program.items().empty() && program.campaign().bought == kept.bought, "the next time");
	// Strikes, which cost and give back at once.
	constexpr std::uint32_t kStrike = 0xE1856357;
	assets::Armory struck = armory;
	struck.firearms.weapons.emplace_back();
	struck.firearms.weapons.back().name = kStrike;
	struck.firearms.weapons.back().cost = 200;
	struck.firearms.weapons.emplace_back();
	struck.firearms.weapons.back().name = 0xD5C21B52;  // a supply drop
	struck.firearms.weapons.back().cost = 100;
	MenuProgram caller({&scripts, nullptr, &cards, &*texts, &teams, nullptr, &struck});
	apps::Campaign rich = kept;
	rich.equity = 450;
	caller.resume(rich);
	caller.call("OpsMap_SetMission", "One 0");
	const auto call = [&](double who, double place, double way) {
		caller.set("valve_UiCharSet", who);
		caller.set("valve_ArmorySelIdx", place);
		caller.set("valve_ArmorySelDir", way);
		caller.call("armory_UpdateArmory", "");
		return std::pair{int{caller.strikes()}, ui::toNumber(*caller.get("game_playerCE"))};
	};
	check(call(1, 11, 2) == std::pair{1, 450.0} && ui::toText(*caller.get("armory_maTotal1")) == "1" && ui::toText(*caller.get("armory_maCost1")) == "200", "one is there");
	check(call(1, 11, 1) == std::pair{2, 250.0} && call(1, 11, 1) == std::pair{3, 50.0} && call(1, 11, 1) == std::pair{3, 50.0}, "no more than three");
	check(call(1, 11, 0) == std::pair{2, 250.0} && call(1, 11, 0) == std::pair{1, 450.0} && call(1, 11, 0) == std::pair{0, 650.0} && call(1, 11, 0) == std::pair{0, 650.0}, "given back, also the one that was there");
	check(call(1, 11, 1) == std::pair{1, 450.0} && call(2, 11, 1).first == 1 && call(1, 12, 1).first == 1 && call(1, 11, 2).first == 1, "only so");
	check(call(1, 11, 1).first == 2 && call(1, 11, 1) == std::pair{3, 50.0} && ui::toText(*caller.get("armory_maTotal1")) == "3" && caller.campaign().strikes == 3, "stay");
	// Drops the same, of one at most, for 100.
	const auto drop = [&](double way) {
		(void)call(1, 12, way);
		return std::pair{int{caller.drops()}, ui::toNumber(*caller.get("game_playerCE"))};
	};
	check(drop(2) == std::pair{1, 50.0} && ui::toText(*caller.get("armory_maTotal2")) == "1" && ui::toText(*caller.get("armory_maCost2")) == "100", "a drop is there");
	check(drop(1) == std::pair{1, 50.0} && drop(0) == std::pair{0, 150.0} && drop(0) == std::pair{0, 150.0} && drop(1) == std::pair{1, 50.0} && caller.strikes() == 3, "one at most, given back");
	check(drop(0) == std::pair{0, 150.0} && caller.campaign().drops == 0 && call(1, 11, 0).first == 2 && caller.drops() == 0, "kept, and strikes apart");
	(void)call(1, 11, 1);
	ui::SessionState open;
	for (const auto how : {MenuProgram::Over::Lost, MenuProgram::Over::Left}) {
		caller.finish(how, open, apps::MissionResult{0, 0, 7});
		check(caller.strikes() == 3, "also when it is not won");
	}
	caller.finish(MenuProgram::Over::Won, open);
	check(caller.strikes() == 3, "or nothing is known of it");
	caller.finish(MenuProgram::Over::Won, open, apps::MissionResult{0, 1, 7, 1});
	check(caller.strikes() == 1 && caller.drops() == 1, "won, what was not called is left");
	check(caller.campaign().influence == 7, "and influence is earned, only then");
	caller.finish(MenuProgram::Over::Won, open, apps::MissionResult{0, 1, -10});
	check(caller.campaign().influence == -3, "or lost");
	caller.call("OpsMap_SetMission", "One 0");
	call(1, 1, 1);
	check(caller.items().empty(), "with less than none there is nothing to choose");
	apps::Campaign famed = caller.campaign();
	famed.influence = 200;
	caller.resume(famed);
	caller.set("valve_DoNotResetArmory", 1.0);
	call(1, 1, 0);
	check(!caller.items().empty() && caller.items().front() == kFamed, "and more with influence");
	caller.finish(MenuProgram::Over::Won, open, apps::MissionResult{0, 9, 7});
	check(caller.strikes() == 3, "no more than there can be");
	caller.resume({});
	check(call(1, 11, 1) == std::pair{1, 0.0}, "not without equity");
	MenuProgram none({&scripts, nullptr, &cards, &*texts, &teams, nullptr});
	none.resume(kept);
	none.call("OpsMap_SetMission", "One 0");
	none.set("valve_UiCharSet", 1.0);
	none.set("valve_ArmorySelIdx", 1.0);
	for (const double way : {0.0, 1.0, 2.0}) {
		none.set("valve_ArmorySelDir", way);
		none.call("armory_UpdateArmory", "");
	}
	none.call("armory_Confirm", "1");
	check(none.items().empty() && none.campaign().equity == 20, "without an armory");
}

}  // namespace

// A supply drop's armory: the player's loadout, changed only to what costs nothing, and what the movie is told.
void testDrop() {
	const assets::Armory armory = stock();
	const auto texts = formats::Texts::parse(built::texts({{0xA0 + kRifle, "RIFLE"}, {0xA0 + kDear, "DEAR"}, {0xA0 + kFamed, "FAMED"}, {0x736624D4, "NEEDED"}}));
	if (!texts) {
		return check(false, "texts");
	}
	apps::DropPage page(armory, *texts, {given(), 270, 200, "FINE", {}});
	const auto text = [&](std::string_view name) { const auto got = page.get(name); return got ? ui::toText(*got) : std::string("none"); };
	check(text("armory_primaryWeaponName") == "RIFLE" && text("game_playerCE") == "270" && text("game_playerLI") == "FINE" && text("armory_type") == "3" && text("armory_requiredString") == "NEEDED", "what is shown");
	check(text("valve_UiCharSet") == "1" && text("valve_Other") == "0" && text("other") == "none", "the player's, and kept");
	const auto go = [&](double way) {
		page.set("valve_ArmorySelIdx", 1.0);
		page.set("valve_ArmorySelDir", way);
		page.call("armory_UpdateArmory", "");
		return page.loadout().items[0];
	};
	check(go(1) == kFamed && text("armory_primaryWeaponName") == "FAMED", "what costs nothing is passed over to");
	check(go(1) == kRifle && go(0) == kFamed, "round and round");
	apps::DropPage bought(armory, *texts, {given(), 0, 0, "", {kDear}});
	bought.set("valve_ArmorySelIdx", 1.0);
	bought.set("valve_ArmorySelDir", 1.0);
	bought.call("armory_UpdateArmory", "");
	check(bought.loadout().items[0] == kDear, "what was bought is free");
	page.call("armory_Confirm", "1");
	page.call("armory_Attach3DNode", "1 3DNodePrim");
	check(page.loadout().items[0] == kFamed && page.undone().size() == 1, "nothing is bought here, and what is not done is told");
}

// Where the models of the items go: by the slot, and none where it was not seen.
void testSlots() {
	const auto primary = apps::slotView(0), first = apps::slotView(2), last = apps::slotView(4);
	check(primary && primary->size == 10 && primary->middle == std::array<float, 2>{93.2f, 100.5f} && primary->rows[1][1] == -1, "the primary");
	check(first && first->rows[0][0] < 1 && last && last->size == 15 && last->rows[0][0] == 1, "equipment, the first two turned");
	check(apps::slotView(7) && apps::slotView(7)->size == 20 && !apps::slotView(8), "the secondary's attachment, and nothing after it");
}

// The team screen's soldier: where a point comes, and a vertex moved by its bones.
void testSoldier() {
	using apps::TeamSoldier;
	const auto near = [](float a, float b) { return std::abs(a - b) < 1e-4f; };
	const auto root = TeamSoldier::onScreen({-5, -10, -40});
	check(root && near((*root)[0], -5 * 1.571045f / 40) && near((*root)[1], 10 * 2.7724f / 40), "the root, left and low, y down");
	check(!TeamSoldier::onScreen({0, 0, 1}) && !TeamSoldier::onScreen({0, 0, 0}), "nothing behind the eye");
	// Whom valve_UiCharSet names: the player first, the teammate among the next three.
	check(TeamSoldier::place(1, 6) == 0 && TeamSoldier::place(3, 6) == 2 && TeamSoldier::place(4, 6) == 3, "the player and the others by their order");
	check(!TeamSoldier::place(0, 6) && !TeamSoldier::place(5, 6) && !TeamSoldier::place(3, 2), "nobody else, and nobody who is not there");
	convert::Unposed v;
	v.position = {1, 2, 3};
	check(TeamSoldier::skinned(v, {}) == std::array<float, 3>{1, 2, 3}, "without weights as it is");
	convert::Matrix moved = formats::node::kIdentity;
	moved[12] = 10;
	v.weights[0] = 0.5f;
	v.bones[0] = 1;
	v.weights[1] = 0.5f;
	v.bones[1] = 0;
	const auto at = TeamSoldier::skinned(v, {formats::node::kIdentity, moved});
	check(near(at[0], 6) && near(at[1], 2) && near(at[2], 3), "half by each of two bones");
	v.bones[0] = 9;
	check(near(TeamSoldier::skinned(v, {formats::node::kIdentity})[0], 0.5f), "not by a bone that is not there");
}

// More info: the record's sort and name and its description, whether it is the player's, and how it fires; the node it is shown on.
void testMoreInfo() {
	assets::Armory armory = stock();
	armory.firearms.weapons[0].title = 0xC1;
	armory.firearms.weapons[0].about = 0xC2;
	armory.firearms.weapons[0].modes = formats::kSingle | formats::kAutomatic;
	const auto texts = formats::Texts::parse(built::texts({{0xA0 + kRifle, "RIFLE"}, {0xA0 + kDear, "DEAR"}, {0xC1, "ASSAULT: RIFLE"}, {0xC2, "IT SHOOTS"}, {0x04BFA39A, "Auto"},
															{0x23094FAC, "Locked"}, {0x2EE2B10F, "Available"}, {0x53E23BB6, "Single"}}));
	if (!texts) {
		return check(false, "texts");
	}
	const auto shown = [&](std::uint32_t primary, std::size_t now) {
		assets::Loadout has = given();
		has.items[0] = primary;
		std::map<std::string, std::string> out;
		for (const auto &[name, value] : apps::shownOf(armory, *texts, has, {}, 0, now)) {
			out[name] = ui::toText(value);
		}
		return out;
	};
	auto rifle = shown(kRifle, 0);
	check(rifle["armory_currentItemName"] == "ASSAULT: RIFLE" && rifle["armory_currentItemDesc"] == "IT SHOOTS" && rifle["armory_currentItemStatus"] == "Available" &&
			  rifle["armory_currentItemFireModes"] == "Single, Auto",
		  "of a weapon");
	auto dear = shown(kDear, 0);
	check(dear["armory_currentItemName"] == "DEAR" && dear["armory_currentItemDesc"].empty() && dear["armory_currentItemStatus"] == "Locked", "without keys, and not bought");
}

int main() {
	testSoldier();
	testSlots();
	testDrop();
	testOffered();
	testChanged();
	testBuying();
	return failures == 0 ? 0 : 1;
}
