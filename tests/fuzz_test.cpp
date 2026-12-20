#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "apps/fuzz.h"

using namespace socom;
using namespace socom::apps;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

sim::Ground floor() { return sim::Ground(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12}}); }

void testScript() {
	const fuzz::Script a = fuzz::generate(7, 2000), b = fuzz::generate(7, 2000), c = fuzz::generate(8, 2000);
	int steps = 0;
	for (const auto &[count, input] : a) {
		steps += count;
		check(count > 0 && input.twoSticks, "a run of the modern scheme");
	}
	check(steps >= 2000 && steps < 2000 + 240, "as many steps as asked, to the last run");
	check(fuzz::write(a) == fuzz::write(b), "the same seed gives the same input");
	check(fuzz::write(a) != fuzz::write(c), "another seed another input");
	const auto back = fuzz::read(fuzz::write(a));
	check(back && fuzz::write(*back) == fuzz::write(a), "what is written is read back");
	// What is read is checked: a file is no more to be trusted than a disc.
	for (const char *bad : {"1 2 3", "1 300 0 0 0 0", "-1 0 0 0 0 0", "1 0 0 99999 0 0", "1 0 0 0 0 4096", "x"}) {
		check(!fuzz::read(bad), std::string("refused: ") + bad);
	}
	check(fuzz::read("")->empty(), "nothing is an empty script");
}

void testWatch() {
	const sim::Ground ground = floor();
	const std::array<std::array<float, 3>, 2> box{{{-300, -50, -300}, {300, 50, 300}}};
	sim::State state = sim::start(ground, {0, 0, 0}, 0);
	fuzz::Watch watch(ground, box, 0);
	std::size_t said = 0;
	for (int i = 0; i < 200; ++i) {
		sim::step(ground, sim::rules::all(), state, {.stickY = 0});
		said += watch.look(state).size();
	}
	check(said == 0, "a walk on a floor is quiet: " + std::to_string(said));
	state.player.position[0] = 350;
	check(!watch.look(state).empty(), "outside the box");
	state.player.position = {0, 0, 0};
	state.player.position[1] = std::nanf("");
	check(!watch.look(state).empty(), "not a number");
	state.player.position = {0, 0, 0};
	(void)watch.look(state);
	state.player.position[1] = 40;
	state.player.grounded = true;
	check(!watch.look(state).empty(), "a jump in height");
	state.player.position = {0, 0, 0};
	(void)watch.look(state);
	state.player.position = {30, 0, 0};
	check(!watch.look(state).empty(), "a leap across");
}

// A floor and a desk 5 high on it from x 100 to 140: who rests on its edge from beside it stands over the floor.
void testInAir() {
	const sim::Ground ground(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12},
																	 {{{100, 5, -20}, {100, 5, 20}, {140, 5, 20}, {140, 5, -20}}, 12}});
	sim::State state = sim::start(ground, {0, 0, 0}, 0);
	state.tick = 600;
	sim::Person on, beside;
	on.name = 7;
	on.health = beside.health = 1;
	on.position = {120, 5, 0};
	beside.position = {96, 5 + std::sqrt(20.0f) - 6, 0};  // as a body of radius 6 rests on the edge, 4 from it
	state.people = {on};
	fuzz::Watch quiet(ground, std::nullopt, 7);
	(void)quiet.look(state);
	state.tick = 660;
	check(quiet.look(state).empty(), "on the desk and on the floor is quiet");
	state.tick = 600;
	state.people.push_back(beside);
	fuzz::Watch watch(ground, std::nullopt, 7);
	check(watch.look(state).empty(), "not at the first look: one who walks over a ridge rests on its top as they pass");
	state.tick = 660;
	const auto said = watch.look(state);
	check(said.size() == 1 && said.front().find("person 1 rests on an edge 4.0 beside") != std::string::npos, "beside the desk, in the air: " + (said.empty() ? std::string("nothing") : said.front()));
	state.tick = 720;
	check(watch.look(state).empty(), "told once");
	// The player rests on such an edge as the game's does, put 2 to 5 from a desk's (re/gameplay-collision.md, "Edges are stood on, in the
	// air"): not told of; further than was seen, they are.
	const auto player = [&](float aside) {
		sim::State alone = sim::start(ground, {100 - aside, 5 + std::sqrt(36 - aside * aside) - 6, 0}, 0);
		alone.player.grounded = true;
		alone.tick = 600;
		fuzz::Watch looks(ground, std::nullopt, 0);
		(void)looks.look(alone);
		alone.tick = 660;
		return looks.look(alone);
	};
	check(player(4).empty() && player(5).empty(), "the player 4 or 5 beside the edge of a desk, as the game's");
	const auto far = player(5.5f);
	check(far.size() == 1 && far.front().find("the player rests on an edge 5.5 beside") != std::string::npos, "the player 5.5 beside it: " + (far.empty() ? std::string("nothing") : far.front()));
	// Feet on the floor at the foot of a box 2.7 high, the sphere touching its edge 5 aside as well: on the floor.
	const sim::Ground box(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12},
																  {{{101, 2.7f, -20}, {101, 2.7f, 20}, {141, 2.7f, 20}, {141, 2.7f, -20}}, 12}});
	sim::State flat = state;
	flat.people = {beside};
	flat.people.front().position = {96, 2.7f + std::sqrt(11.0f) - 6, 0};
	check(box.support(96, 0, 1) && !box.support(96, 0, 1)->face, "the sphere rests on the box's edge");
	fuzz::Watch onMat(box, std::nullopt, 7);
	(void)onMat.look(flat);
	flat.tick += 60;
	check(onMat.look(flat).empty(), "at the foot of a box");
	// On a ledge 0.7 over the floor, the sphere touching the edge of a step 2.23 high 4 aside, as high as the feet: on the ledge, as
	// POLAND_MINE's teammate stood (fuzz seed 2 with --place).
	const sim::Ground ledge(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12},
																	{{{80, 0.7f, -20}, {80, 0.7f, 20}, {100, 0.7f, 20}, {100, 0.7f, -20}}, 12},
																	{{{100, 2.23f, -20}, {100, 2.23f, 20}, {140, 2.23f, 20}, {140, 2.23f, -20}}, 12}});
	sim::State onLedge = state;
	onLedge.people = {beside};
	onLedge.people.front().position = {96, 0.7f, 0};
	const auto rest = ledge.support(96, 0, 1.2f);
	check(rest && !rest->face && std::abs(rest->feet - 0.7f) < 0.05f, "the sphere rests on the step's edge, as high as the ledge");
	fuzz::Watch onTop(ledge, std::nullopt, 7);
	(void)onTop.look(onLedge);
	onLedge.tick += 60;
	const auto ledgeSaid = onTop.look(onLedge);
	check(ledgeSaid.empty(), "on a ledge as high as the edge the sphere touches: " + (ledgeSaid.empty() ? std::string("nothing") : ledgeSaid.front()));
	state.people = {on};
	state.people.front().position = beside.position;
	fuzz::Watch mate(ground, std::nullopt, 7);
	(void)mate.look(state);
	state.tick = 780;
	const auto told = mate.look(state);
	check(!told.empty() && told.front().find("the teammate rests") != std::string::npos, "the teammate is named");
	// One 1 from a wall 40 high is in it, nearer than the game's teammate comes; not told while the start puts people down.
	const sim::Ground walled(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12},
																	 {{{-100, 0, 20}, {-100, 40, 20}, {100, 40, 20}, {100, 0, 20}}, 12},
																	 {{{100, 0, 20}, {100, 40, 20}, {-100, 40, 20}, {-100, 0, 20}}, 12}});
	sim::State inWall = state;
	inWall.people = {beside};
	inWall.people.front().position = {0, 0, 19};
	inWall.tick = 0;
	fuzz::Watch walls(walled, std::nullopt, 0);
	const auto wallSaid = [&](std::uint64_t tick) {
		inWall.tick = tick;
		return std::ranges::any_of(walls.look(inWall), [](const std::string &one) { return one.find("into a wall") != std::string::npos; });
	};
	check(!wallSaid(0) && !wallSaid(60), "not at the start's putting down");
	check(wallSaid(120), "in a wall after that");
	inWall.people.front().position = {0, 0, 17.6f};
	fuzz::Watch near(walled, std::nullopt, 0);
	inWall.tick = 0;
	(void)near.look(inWall);
	inWall.tick = 120;
	check(std::ranges::none_of(near.look(inWall), [](const std::string &one) { return one.find("into a wall") != std::string::npos; }), "2.4 from it is not");
	// Pushed as far by the riser of a step 6 high is not: the game's teammate comes to 0.12 of one before it is on its top.
	const sim::Ground stepped(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12},
																	 {{{-100, 0, 20}, {-100, 6, 20}, {100, 6, 20}, {100, 0, 20}}, 12},
																	 {{{100, 0, 20}, {100, 6, 20}, {-100, 6, 20}, {-100, 0, 20}}, 12},
																	 {{{-100, 6, 20}, {-100, 6, 60}, {100, 6, 60}, {100, 6, 20}}, 12}});
	inWall.people.front().position = {0, 0, 19.5f};
	const auto riser = stepped.clear(inWall.people.front().position);
	fuzz::Watch step(stepped, std::nullopt, 0);
	inWall.tick = 0;
	(void)step.look(inWall);
	inWall.tick = 120;
	check(std::hypot(riser[0], riser[1]) > 4.3f && std::ranges::none_of(step.look(inWall), [](const std::string &one) { return one.find("into a wall") != std::string::npos; }),
		  "pushed " + std::to_string(std::hypot(riser[0], riser[1])) + " by the riser of a step is not");
	// One 2 under a floor is in the ground; one on it is not.
	const auto grounded = [&](float height) {
		sim::State under = state;
		under.people = {beside};
		under.people.front().position = {20, height, 20};
		fuzz::Watch looks(ground, std::nullopt, 0);
		under.tick = 0;
		(void)looks.look(under);
		under.tick = 120;
		return std::ranges::any_of(looks.look(under), [](const std::string &one) { return one.find("under the ground") != std::string::npos; });
	};
	check(grounded(-2) && !grounded(0), "under the ground, and not on it");
}

}  // namespace

void testPlace() {
	const sim::Ground ground = floor();
	formats::AiGrid grid;
	formats::AiGrid::Map map;
	map.low = {-100, -10, -100};
	map.high = {100, 10, 100};
	map.width = map.depth = 20;
	for (std::uint32_t z = 0; z < 20; ++z) {
		map.rows.push_back({0, 20, 20 * z});
		for (std::uint32_t x = 0; x < 20; ++x) {
			const bool free = x >= 10;
			map.cells.push_back(free ? std::uint8_t{2} : formats::AiGrid::kBlocked);
			map.kinds.push_back(free ? std::uint8_t{1} : formats::AiGrid::kNoKind);
		}
	}
	grid.maps.push_back(map);
	std::set<float> seen;
	for (std::uint64_t seed = 1; seed < 30; ++seed) {
		const auto there = fuzz::place(grid, ground, seed);
		check(there && (*there)[0] > 0 && (*there)[1] == 0 && std::abs((*there)[0]) < 100 && std::abs((*there)[2]) < 100, "on the floor, in a free cell");
		check(there == fuzz::place(grid, ground, seed), "the same seed gives the same place");
		seen.insert(there ? (*there)[0] * 1000 + (*there)[2] : 0);
	}
	check(seen.size() > 10, "other seeds other places");
	for (auto &cell : grid.maps[0].cells) {
		cell = formats::AiGrid::kBlocked;
	}
	check(!fuzz::place(grid, ground, 1), "no place where nothing can be walked");
	check(!fuzz::place({}, ground, 1), "no place with no map");
}

// A teammate who stays far from the player for 20 s is told of, but not where the grid has no way between them, as where
// --fuzz-place put the player on MOUNTAIN (seeds 5 and 6).
void testMateStays() {
	const auto gridOf = [](bool walled) {
		formats::AiGrid::Map map;
		map.low = {-200, -10, -200};
		map.high = {200, 10, 200};
		map.width = map.depth = 40;
		for (std::uint32_t z = 0; z < 40; ++z) {
			map.rows.push_back({0, 40, 40 * z});
			for (std::uint32_t x = 0; x < 40; ++x) {
				const bool free = !walled || z != 30;
				map.cells.push_back(free ? std::uint8_t{2} : formats::AiGrid::kBlocked);
				map.kinds.push_back(free ? std::uint8_t{1} : formats::AiGrid::kNoKind);
			}
		}
		return formats::AiGrid{{map}};
	};
	const sim::Ground ground = floor();
	const auto told = [&](const formats::AiGrid *grid) {
		sim::State state = sim::start(ground, {5, 0, 175}, 0);
		sim::Person mate;
		mate.name = 7;
		mate.health = 1;
		mate.position = {5, 0, 5};
		state.people = {mate};
		fuzz::Watch watch(ground, std::nullopt, 7, grid);
		bool said = false;
		for (std::uint64_t tick = 0; tick <= 1500; tick += 60) {
			state.tick = tick;
			for (const std::string &one : watch.look(state)) {
				said = said || one.find("has not moved") != std::string::npos;
			}
		}
		return said;
	};
	const formats::AiGrid open = gridOf(false), walled = gridOf(true);
	check(told(nullptr) && told(&open), "a teammate who stays, with a way to the player");
	check(!told(&walled), "not where the grid has no way to them");
}

// A teammate who walks but comes no nearer the player in 10 s is told of, as POLAND_MINE's went to and fro along a wall (fuzz seed 2,
// --place); not one that comes on, nor one that follows a player who goes away as fast.
void testMatePaces() {
	const sim::Ground ground = floor();
	const auto told = [&](const auto &mateAt, const auto &playerAt) {
		sim::State state = sim::start(ground, {5, 0, 175}, 0);
		sim::Person mate;
		mate.name = 7;
		mate.health = 1;
		state.people = {mate};
		fuzz::Watch watch(ground, std::nullopt, 7);
		bool said = false;
		for (std::uint64_t tick = 0; tick <= 1500; tick += 5) {
			state.tick = tick;
			const float t = static_cast<float>(tick) / 60;
			state.people[0].position = mateAt(t);
			state.player.position = playerAt(t);
			for (const std::string &one : watch.look(state)) {
				said = said || one.find("no nearer") != std::string::npos;
			}
		}
		return said;
	};
	const auto still = [](float) { return sim::Vector{5, 0, 175}; };
	// To and fro over 30, at 15 a second.
	const auto paces = [](float t) { const float u = std::fmod(t * 15, 60.0f); return sim::Vector{5, 0, 5 + (u < 30 ? u : 60 - u)}; };
	check(told(paces, still), "a teammate who goes to and fro, far from the player");
	check(!told([](float t) { return sim::Vector{5, 0, std::min(5 + t * 15, 150.0f)}; }, still), "not one that comes on");
	check(!told([](float t) { return sim::Vector{5, 0, 5 + t * 15}; }, [](float t) { return sim::Vector{5, 0, 175 + t * 15}; }), "nor one that follows a player who goes away");
}

// A teammate with no ground within 1 under them is told of, and how deep under the ground if it is over them; one on it is not.
void testMateUnground() {
	const sim::Ground ground = floor();
	const auto told = [&](const sim::Vector &at, float fall = 0) {
		sim::State state = sim::start(ground, {5, 0, 175}, 0);
		sim::Person mate;
		mate.name = 7;
		mate.health = 1;
		mate.position = at;
		mate.fall = fall;
		state.people = {mate};
		fuzz::Watch watch(ground, std::nullopt, 7);
		std::string said;
		for (std::uint64_t tick = 0; tick <= 240; tick += 60) {
			state.tick = tick;
			for (const std::string &one : watch.look(state)) {
				said += one.find("ground under") != std::string::npos || one.find("none under") != std::string::npos ? one : "";
			}
		}
		return said;
	};
	check(told({5, 0, 5}).empty() && told({5, 0.8f, 5}).empty(), "a teammate on the ground, or less than 1 over it");
	check(told({5, 12, 5}).find("no ground under") != std::string::npos && told({5, 12, 5}, -20).empty(), "one 12 over it, unless falling");
	check(told({900, 0, 5}).find("no ground under") != std::string::npos, "one off the level");
	check(told({5, -12, 5}).find("12.0 under the ground") != std::string::npos, "one 12 under it: " + told({5, -12, 5}));
}

int main() {
	testMateUnground();
	testMatePaces();
	testMateStays();
	testPlace();
	testScript();
	testWatch();
	testInAir();
	return failures == 0 ? 0 : 1;
}
