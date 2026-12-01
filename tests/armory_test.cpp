// What can be chosen for a mission, and buying it.
#include "../src/apps/armory.h"

#include <cstdio>
#include <string>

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
enum : std::uint32_t { kRifle = 1, kDear, kFamed, kLauncher, kPistol, kMine, kBang, kSmoke, kGas, kEmpty, kTube, kQuiet, kScope, kLaser, kHidden };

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
	out.firearms.ammunition = {{0, 0.4f, 0, 0}, {0, 0, 0.7f, 110}, {0, 0, 0, 0, 5}, {0, 0, 0, 150, 4}};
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
	check(all(2) == Names{kMedkit}, "two sorts of grenades at most");
	check(all(3) == Names{kBang, kGas} && all(4) == Names{kSmoke, kGas}, "each thing once");
	assets::Loadout bare = given();
	bare.items[3] = 0;
	check(all(2, 0, bare) == Names{kMedkit, kBang, kGas}, "with one other");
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
	program.resume(kept);
	check(program.items().empty() && program.campaign().bought == kept.bought, "the next time");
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

int main() {
	testOffered();
	testChanged();
	testBuying();
	return failures == 0 ? 0 : 1;
}
