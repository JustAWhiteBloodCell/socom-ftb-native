// What of the menus stays.
#include <zlib.h>

#include <cstdio>
#include <fstream>
#include <limits>
#include <random>

#include "../src/apps/campaign.h"
#include "../src/apps/results.h"

using namespace socom;
using apps::Campaign;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

const std::string kDisc = "TEST-00001";

Campaign some() { return {{{1, 2}, {5, 1}}, {{7, 0xFFFFFF}}, {{"a", 85}, {"b", -0.5}}, 280, 3, "Name", {9, 12}, 3, -45, 0}; }

void testBytes() {
	const auto bytes = apps::saveCampaign(some(), kDisc);
	const auto again = apps::loadCampaign(bytes, kDisc);
	check(again && *again == some(), "comes back" + (again ? "" : ": " + again.error()));
	check(apps::loadCampaign(apps::saveCampaign({}, kDisc), kDisc) == Campaign{}, "an empty one");
	const auto other = apps::loadCampaign(bytes, "TEST-00002");
	check(!other && other.error().contains(kDisc), "of another disc");
	int cut = 0;
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		cut += apps::loadCampaign(std::span(bytes).first(n), kDisc) ? 1 : 0;
		auto changed = bytes;
		changed[n] ^= std::byte{0x10};
		cut += apps::loadCampaign(changed, kDisc) ? 1 : 0;
	}
	check(cut == 0, "cut or changed");
	auto version = bytes;
	version[4] = std::byte{9};
	check(apps::loadCampaign(version, kDisc).error().contains("version"), "another version");
	// The first version had less.
	constexpr std::size_t kBought = 18;  // bytes of what was bought, of strikes, of influence and of drops
	auto first = bytes;
	first.resize(first.size() - 12 - 8 - kBought);
	first[4] = std::byte{1};
	const auto sum = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(first.data()), first.size()));
	for (unsigned i = 0; i < 4; ++i) {
		first.push_back(static_cast<std::byte>(sum >> (8 * i)));
	}
	Campaign less = some();
	less.equity = less.place = 0;
	less.name.clear();
	less.bought.clear();
	less.strikes = 1;
	less.influence = 0;
	less.drops = 1;
	const auto upgraded = apps::loadCampaign(first, kDisc);
	check(upgraded && *upgraded == less, "of the first version");
	// And the second no name.
	auto second = bytes;
	second.resize(second.size() - 4 - 8 - kBought);
	second[4] = std::byte{2};
	const auto sumOf = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(second.data()), second.size()));
	for (unsigned i = 0; i < 4; ++i) {
		second.push_back(static_cast<std::byte>(sumOf >> (8 * i)));
	}
	Campaign unnamed = some();
	unnamed.name.clear();
	unnamed.bought.clear();
	unnamed.strikes = 1;
	unnamed.influence = 0;
	unnamed.drops = 1;
	const auto named = apps::loadCampaign(second, kDisc);
	check(named && *named == unnamed, "of the second version");
	// And the third nothing that was bought.
	auto third = bytes;
	third.resize(third.size() - 4 - kBought);
	third[4] = std::byte{3};
	const auto sumOfThird = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(third.data()), third.size()));
	for (unsigned i = 0; i < 4; ++i) {
		third.push_back(static_cast<std::byte>(sumOfThird >> (8 * i)));
	}
	Campaign poor = some();
	poor.bought.clear();
	poor.strikes = 1;
	poor.influence = 0;
	poor.drops = 1;
	const auto unbought = apps::loadCampaign(third, kDisc);
	check(unbought && *unbought == poor, "of the third version");
	// And the fourth no strikes.
	auto fourth = bytes;
	fourth.resize(fourth.size() - 4 - 6);
	fourth[4] = std::byte{4};
	const auto sumOfFourth = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(fourth.data()), fourth.size()));
	for (unsigned i = 0; i < 4; ++i) {
		fourth.push_back(static_cast<std::byte>(sumOfFourth >> (8 * i)));
	}
	Campaign plain = some();
	plain.strikes = 1;
	plain.influence = 0;
	plain.drops = 1;
	const auto struck = apps::loadCampaign(fourth, kDisc);
	check(struck && *struck == plain, "of the fourth version");
	// And the fifth no influence.
	auto fifth = bytes;
	fifth.resize(fifth.size() - 4 - 5);
	fifth[4] = std::byte{5};
	const auto sumOfFifth = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(fifth.data()), fifth.size()));
	for (unsigned i = 0; i < 4; ++i) {
		fifth.push_back(static_cast<std::byte>(sumOfFifth >> (8 * i)));
	}
	Campaign unknown = some();
	unknown.influence = 0;
	unknown.drops = 1;
	const auto called = apps::loadCampaign(fifth, kDisc);
	check(called && *called == unknown, "of the fifth version");
	// And the sixth no drops.
	auto sixth = bytes;
	sixth.resize(sixth.size() - 4 - 1);
	sixth[4] = std::byte{6};
	const auto sumOfSixth = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(sixth.data()), sixth.size()));
	for (unsigned i = 0; i < 4; ++i) {
		sixth.push_back(static_cast<std::byte>(sumOfSixth >> (8 * i)));
	}
	Campaign undropped = some();
	undropped.drops = 1;
	const auto dropped = apps::loadCampaign(sixth, kDisc);
	check(dropped && *dropped == undropped, "of the sixth version");
	Campaign heaped = some();
	heaped.drops = Campaign::kMostDrops + 1;
	check(!apps::loadCampaign(apps::saveCampaign(heaped, kDisc), kDisc), "too many drops");
	for (const int far : {-Campaign::kMostInfluence - 1, Campaign::kMostInfluence + 1}) {
		Campaign odd = some();
		odd.influence = far;
		check(!apps::loadCampaign(apps::saveCampaign(odd, kDisc), kDisc), "too much influence");
	}
	Campaign many = some();
	many.strikes = Campaign::kMostStrikes + 1;
	check(!apps::loadCampaign(apps::saveCampaign(many, kDisc), kDisc), "too many strikes");
	Campaign greedy = some();
	for (std::uint32_t i = 0; i < Campaign::kMostBought + 1; ++i) {
		greedy.bought.insert(i);
	}
	check(!apps::loadCampaign(apps::saveCampaign(greedy, kDisc), kDisc), "too much that was bought");
	Campaign tooLong = some();
	tooLong.name.assign(64, 'a');
	check(!apps::loadCampaign(apps::saveCampaign(tooLong, kDisc), kDisc), "too long a name");
	auto longer = bytes;
	longer.push_back(std::byte{0});
	check(!apps::loadCampaign(longer, kDisc), "longer");
	Campaign bad = some();
	bad.options["a"] = std::numeric_limits<double>::infinity();
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "no number");
	bad = some();
	bad.options[std::string(65, 'x')] = 1;
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "a long name");
	bad = some();
	bad.equity = 0x1000000;
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "too much");
	bad = some();
	for (std::uint32_t i = 0; i < 5000; ++i) {
		bad.regions[i] = 1;
	}
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "too many");
	std::mt19937 random(3);
	for (int i = 0; i < 20'000; ++i) {
		std::vector<std::byte> wild(random() % 80);
		for (std::byte &b : wild) {
			b = static_cast<std::byte>(random());
		}
		(void)apps::loadCampaign(wild, kDisc);
	}
}

void testFile() {
	const auto directory = std::filesystem::temp_directory_path() / ("socom-campaign-" + std::to_string(std::random_device{}()));
	std::filesystem::create_directory(directory);
	const auto file = directory / "campaign.save";
	const auto none = apps::readCampaign(file, kDisc);
	check(none && !*none, "no file");
	check(apps::writeCampaign(file, {}, kDisc).has_value() && apps::writeCampaign(file, some(), kDisc).has_value(), "written, and again");
	const auto read = apps::readCampaign(file, kDisc);
	check(read && *read && **read == some(), "read");
	check(std::distance(std::filesystem::directory_iterator(directory), {}) == 1, "nothing is left beside it");
	std::ofstream(file, std::ios::binary) << "else";
	check(!apps::readCampaign(file, kDisc), "another file");
	check(!apps::readCampaign(file, directory / "none", kDisc), "nor an older one, where it is refused");
	const auto below = directory / "new" / "campaign.save";
	check(apps::writeCampaign(directory / "older", some(), kDisc).has_value(), "an older one");
	const auto older = apps::readCampaign(below, directory / "older", kDisc);
	check(older && *older && **older == some(), "is taken where there is no new one");
	check(apps::writeCampaign(below, {}, kDisc).has_value(), "a new one");
	const auto newer = apps::readCampaign(below, directory / "older", kDisc);
	check(newer && *newer && **newer == Campaign{} && std::filesystem::exists(directory / "older"), "and not again");
	check(!apps::writeCampaign(file / "campaign.save", some(), kDisc), "nowhere to write");
	// What is there is put aside, each under a name of its own.
	const auto mine = directory / "mine.save";
	check(apps::setAside(mine, true).has_value() && !std::filesystem::exists(directory / "mine.save.old1"), "nothing to put aside");
	// What the player saves stays beside it, and so does a copy of what they delete.
	const auto with = directory / "with.save";
	check(!apps::readSaved(with, kDisc) && apps::deleteSaved(with).has_value(), "nothing was saved");
	Campaign later = some();
	later.name = "Later";
	check(apps::writeSaved(with, some(), kDisc).has_value() && apps::writeCampaign(with, later, kDisc).has_value() && apps::readSaved(with, kDisc) == some() && !apps::readSaved(with, "TEST-00002"), "apart");
	// Going back to it leaves what was played since, however old the file is.
	Campaign newest = later;
	newest.equity = 999;
	check(apps::backToSaved(with, newest, kDisc) == some() && apps::readCampaign(directory / "with.save.old1", kDisc).value_or(std::nullopt) == std::optional(newest), "set aside before going back");
	check(apps::backToSaved(with, some(), kDisc) == some() && !std::filesystem::exists(directory / "with.save.old2"), "not where there is nothing to lose");
	check(apps::writeCampaign(with, later, kDisc).has_value() && !apps::backToSaved(directory / "none.save", later, kDisc) && !std::filesystem::exists(directory / "none.save"), "nothing was saved, so nothing is done");
	check(apps::deleteSaved(with).has_value() && !apps::readSaved(with, kDisc) && apps::readCampaign(with, kDisc).value_or(std::nullopt) == std::optional(later) && std::filesystem::exists(directory / "with.save.saved.old1"), "deleted, but for a copy");
	check(apps::writeCampaign(mine, some(), kDisc).has_value() && apps::setAside(mine, false).has_value() && !std::filesystem::exists(directory / "mine.save.old1"), "one of this version stays");
	check(apps::setAside(mine, true).has_value() && apps::setAside(mine, true).has_value(), "asked for");
	const auto second = apps::readCampaign(directory / "mine.save.old2", kDisc);
	check(std::filesystem::exists(directory / "mine.save.old1") && second && *second && **second == some() && std::filesystem::exists(mine), "copied twice");
	std::ofstream(mine, std::ios::binary) << "short";
	check(apps::setAside(mine, false).has_value() && std::filesystem::exists(directory / "mine.save.old3"), "what is anything else is put aside too");

	const auto result = directory / "result";
	check(!apps::readResult(result), "no result");
	check(apps::writeResult(result, {280, 2, -15, 1}).has_value() && apps::readResult(result) == apps::MissionResult{280, 2, -15, 1}, "a result");
	apps::MissionResult counted{280, 2, -15, 1};
	counted.statistics.counts = {1, 2, 3, 0, 4, 9, 0, 5, 4, 1, 0};
	counted.statistics.crosstalk = {0, 1};
	counted.statistics.grades = {59, 100, 50, 81, 70};
	check(apps::writeResult(result, counted).has_value() && apps::readResult(result) == counted, "with what the page of results shows");
	const std::string good = "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
	std::ofstream(result, std::ios::binary) << good;
	check(apps::readResult(result) == apps::MissionResult{5, 1, 1, 1}, "all of them 0");
	for (const std::string text : {"", "equity 5\n", "socom-me mission result 1\nequity 5", "socom-me mission result 1\nequity -5\n", "socom-me mission result 1\nequity 16777216\n", "socom-me mission result 1\nequity \n",
								   "socom-me mission result 1\nequity 5\nmore\n", "socom-me mission result 2\nequity 5\n", "socom-me mission result 2\nequity 5\nstrikes 4\n", "socom-me mission result 2\nequity 5\nstrikes -1\n",
								   "socom-me mission result 2\nequity 5\nstrikes \n", "socom-me mission result 2\nequity 16777216\nstrikes 1\n", "socom-me mission result 2\nequity 5\nstrikes 1\nmore\n", "socom-me mission result 3\nequity 5\nstrikes 1\n", "socom-me mission result 3\nequity 5\nstrikes 4\ninfluence 1\n", "socom-me mission result 3\nequity 5\nstrikes 1\ninfluence 16777216\n",
								   "socom-me mission result 3\nequity 5\nstrikes 1\ninfluence \n", "socom-me mission result 3\nequity 16777216\nstrikes 1\ninfluence 1\n", "socom-me mission result 3\nequity 5\ninfluence 1\nstrikes 1\n",
								   "socom-me mission result 3\nequity 5\nstrikes 1\ninfluence 1\n", "socom-me mission result 4\nequity 5\nstrikes 1\ninfluence 1\n", "socom-me mission result 4\nequity 5\nstrikes 1\ninfluence 1\ndrops 2\n",
								   "socom-me mission result 4\nequity 5\nstrikes 1\ninfluence 1\ndrops \n", "socom-me mission result 4\nequity 5\nstrikes 1\ndrops 1\ninfluence 1\n",
								   "socom-me mission result 4\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\n", "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 101\n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 -1\n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0  0\n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 \n",
								   "socom-me mission result 5\nequity 5\nstrikes 1\ninfluence 1\ndrops 1\nstatistics 70000 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"}) {
		std::ofstream(result, std::ios::binary) << text;
		check(!apps::readResult(result), "not a result: " + text);
	}
	std::filesystem::remove_all(directory);
}

}  // namespace

// What a mission's state gives the page of results.
void testStatistics() {
	sim::Story story;
	const auto objective = [&](std::uint32_t variable, bool primary, bool bonus) {
		formats::Mission::Objective one;
		one.variable = variable;
		one.primary = primary;
		one.bonus = bonus;
		story.mission.objectives.push_back(one);
	};
	objective(1, true, false);
	objective(2, true, false);
	objective(3, false, false);
	objective(4, false, true);
	objective(0, true, false);  // without a variable: not one
	sim::State state;
	state.scripts.variables = {{1, 1}, {2, 2}, {3, 1}, {4, 1}};
	state.tally.kills = 4;
	state.tally.headShots = 2;
	state.tally.commands = 5;
	const apps::Statistics shown = apps::statistics(story, state);
	check(shown.counts == std::array<std::uint16_t, 11>{2, 0, 0, 0, 0, 4, 0, 5, 1, 1, 1}, "counts, and objectives done, a failed one not");
	check(shown.crosstalk == std::array<std::uint16_t, 2>{0, 0}, "no crosstalk");
	// Stealth 50; accuracy 100, as nobody fired; teamwork 95; objectives all primary ones (a failed one counts) and the one secondary: 93.
	check(shown.grades == std::array<std::uint8_t, 5>{50, 100, 95, 93, 91}, "grades");
	state.tally.shots = 6;
	check(apps::statistics(story, state).grades[1] == 33, "accuracy, as sim works it out, once the player has fired");
}

int main() {
	testStatistics();
	testBytes();
	testFile();
	return failures == 0 ? 0 : 1;
}
