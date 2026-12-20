#include "fuzz.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <sstream>

#include "sim/ai.h"
#include "sim/ai_way.h"
#include "sim/rules.h"

namespace socom::apps::fuzz {

namespace {

constexpr int kFire = 1, kReload = 2, kMode = 4, kCircle = 8, kStance = 16, kStrafe = 32, kLock = 64, kFreeLook = 128, kZoomIn = 256, kZoomOut = 512, kTwoSticks = 1024;
constexpr float kHighest = 1e4f;  // over any level, to find the ground over one deep in it

int bitsOf(const sim::Input &input) {
	return (input.fire ? kFire : 0) | (input.reload ? kReload : 0) | (input.mode ? kMode : 0) | (input.circle ? kCircle : 0) | (input.stance ? kStance : 0) | (input.strafe ? kStrafe : 0) |
		   (input.lock ? kLock : 0) | (input.freeLook ? kFreeLook : 0) | (input.zoomIn ? kZoomIn : 0) | (input.zoomOut ? kZoomOut : 0) | (input.twoSticks ? kTwoSticks : 0);
}

sim::Input fromBits(int bits) {
	sim::Input out;
	out.fire = bits & kFire;
	out.reload = bits & kReload;
	out.mode = bits & kMode;
	out.circle = bits & kCircle;
	out.stance = bits & kStance;
	out.strafe = bits & kStrafe;
	out.lock = bits & kLock;
	out.freeLook = bits & kFreeLook;
	out.zoomIn = bits & kZoomIn;
	out.zoomOut = bits & kZoomOut;
	out.twoSticks = bits & kTwoSticks;
	return out;
}

}  // namespace

std::optional<sim::Vector> place(const formats::AiGrid &grid, const sim::Ground &ground, std::uint64_t seed) {
	std::vector<sim::Vector> all;
	for (const formats::AiGrid::Map &map : grid.maps) {
		for (std::uint32_t z = 0; z < map.depth; ++z) {
			for (std::uint32_t x = 0; x < map.width; ++x) {
				if (map.at(x, z) == formats::AiGrid::kBlocked || map.at(x, z) == 0 || map.kindAt(x, z) == formats::AiGrid::kNoKind) {
					continue;
				}
				const float wx = map.low[0] + (static_cast<float>(x) + 0.5f) * formats::AiGrid::kCell, wz = map.low[2] + (static_cast<float>(z) + 0.5f) * formats::AiGrid::kCell;
				if (const auto support = ground.support(wx, wz, map.high[1])) {
					all.push_back({wx, support->feet, wz});
				}
			}
		}
	}
	if (all.empty()) {
		return std::nullopt;
	}
	std::mt19937_64 random(seed);
	return all[random() % all.size()];
}

Script generate(std::uint64_t seed, int steps) {
	std::mt19937_64 random(seed);
	const auto below = [&](std::uint64_t n) { return static_cast<int>(random() % n); };
	Script out;
	int made = 0;
	while (made < steps) {
		sim::Input input;
		input.twoSticks = true;  // the modern scheme: the stick walks, the other looks
		// Where to: eight ways and standing, mostly forward, as a player goes.
		constexpr std::array<std::array<int, 2>, 9> kWays{{{0, 0}, {0, 0}, {0, 0}, {0, 1}, {0, -1}, {1, 0}, {-1, 0}, {1, 1}, {-1, 1}}};
		const auto way = kWays[static_cast<std::size_t>(below(kWays.size()))];
		const int speed = below(3) == 0 ? 1 : 0;  // a walk or a run: half the stick or all
		const int full = speed == 0 ? 127 : 64;
		input.stickX = static_cast<std::uint8_t>(128 + way[0] * full);
		input.stickY = static_cast<std::uint8_t>(128 - way[1] * full);
		if (below(2) == 0) {
			input.lookX = static_cast<std::int16_t>(below(2400) - 1200);  // hundredths of a degree a step
		}
		if (below(3) == 0) {
			input.lookY = static_cast<std::int16_t>(below(800) - 400);
		}
		input.fire = below(6) == 0;
		input.lock = below(10) == 0;
		input.strafe = below(12) == 0;
		input.freeLook = below(14) == 0;
		// What takes a press: a run of one step, so that it is a tap, then the rest of the stretch.
		const int tap = below(14);
		sim::Input pressed = input;
		pressed.stance = tap == 0;
		pressed.reload = tap == 1;
		pressed.circle = tap == 2 || tap == 3;
		pressed.mode = tap == 4;
		pressed.zoomIn = tap == 5;
		pressed.zoomOut = tap == 6;
		const int length = 10 + below(230);
		if (tap <= 6) {
			out.emplace_back(2, pressed);
			made += 2;
		}
		out.emplace_back(length, input);
		made += length;
	}
	return out;
}

std::string write(const Script &script) {
	std::ostringstream out;
	for (const auto &[count, input] : script) {
		out << count << ' ' << int{input.stickX} << ' ' << int{input.stickY} << ' ' << input.lookX << ' ' << input.lookY << ' ' << bitsOf(input) << '\n';
	}
	return out.str();
}

std::expected<Script, std::string> read(std::string_view text) {
	std::istringstream in{std::string(text)};
	Script out;
	for (std::string line; std::getline(in, line);) {
		if (line.empty()) {
			continue;
		}
		std::istringstream one(line);
		int count = 0, x = 0, y = 0, lookX = 0, lookY = 0, bits = 0;
		if (!(one >> count >> x >> y >> lookX >> lookY >> bits) || count < 0 || count > 1'000'000 || x < 0 || x > 255 || y < 0 || y > 255 || lookX < INT16_MIN || lookX > INT16_MAX || lookY < INT16_MIN ||
			lookY > INT16_MAX || bits < 0 || bits >= 2 * kTwoSticks) {
			return std::unexpected("not a run of input: " + line);
		}
		sim::Input input = fromBits(bits);
		input.stickX = static_cast<std::uint8_t>(x);
		input.stickY = static_cast<std::uint8_t>(y);
		input.lookX = static_cast<std::int16_t>(lookX);
		input.lookY = static_cast<std::int16_t>(lookY);
		out.emplace_back(count, input);
	}
	return out;
}

std::vector<std::string> Watch::look(const sim::State &state) {
	std::vector<std::string> out;
	const auto say = [&](const std::string &what, const sim::Vector &at) {
		char where[96];
		std::snprintf(where, sizeof where, " at %.1f %.1f %.1f", static_cast<double>(at[0]), static_cast<double>(at[1]), static_cast<double>(at[2]));
		out.push_back("step " + std::to_string(state.tick) + ": " + what + where);
	};
	const auto finite = [](const sim::Vector &at) { return std::isfinite(at[0]) && std::isfinite(at[1]) && std::isfinite(at[2]); };
	const sim::Vector &at = state.player.position;
	if (!finite(at) || !std::isfinite(state.player.health) || !std::isfinite(state.player.yaw)) {
		say("the player is not a number", {0, 0, 0});
		return out;
	}
	const bool scene = state.scene.script != 0;
	if (before_ && !scene) {
		const float flat = std::hypot(at[0] - (*before_)[0], at[2] - (*before_)[2]);
		if (state.player.position == state.player.home && flat > 5) {
			say("the player was put back at the start from " + std::to_string(static_cast<int>((*before_)[0])) + " " + std::to_string(static_cast<int>((*before_)[1])) + " " + std::to_string(static_cast<int>((*before_)[2])), at);
		} else if (flat > 12) {
			say("the player moved " + std::to_string(static_cast<int>(flat)) + " in a step", at);
		} else if (state.player.grounded && std::abs(at[1] - (*before_)[1]) > 30) {
			say("the player's height jumped " + std::to_string(static_cast<int>(at[1] - (*before_)[1])) + " in a step", at);
		}
	}
	before_ = at;
	if (box_ && state.tick >= outsideAt_) {
		const auto &low = (*box_)[0], &high = (*box_)[1];
		if (at[0] < low[0] || at[0] > high[0] || at[2] < low[2] || at[2] > high[2] || at[1] < low[1] - 100 || at[1] > high[1] + 100) {
			say("the player is outside the level's box", at);
			outsideAt_ = state.tick + 600;
		}
	}
	// Who is in a wall, or not a number. In a wall is nearer than 2 to it, a push over 4.3 with the wall's sphere of 6.3: the game's teammate
	// came to 2.35 from a wall 40 high (watch_gameplay_mate_edges.py), and the engine's go() slides round a corner to 2. Not until 60 steps after the first look, as people put down at
	// the start are still being put where they stand.
	if (!first_) {
		first_ = state.tick;
	}
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const sim::Person &person = state.people[i];
		if (!finite(person.position)) {
			say("person " + std::to_string(i) + " is not a number", {0, 0, 0});
			continue;
		}
		if (person.health > 0 && state.tick > *first_ + 60 && !inWalls_.contains(static_cast<std::uint32_t>(i))) {
			// Not the riser of a step, to which the game's teammate comes within 0.12 before it is on its top.
			const auto push = ground_->clear(person.position);
			const float pushed = std::hypot(push[0], push[1]);
			if (pushed > 4.3f && state.tick % 60 == 0 && !sim::isStep(*ground_, person.position, {-push[0] / pushed, -push[1] / pushed})) {
				inWalls_.insert(static_cast<std::uint32_t>(i));
				say("person " + std::to_string(i) + " is " + std::to_string(static_cast<int>(std::hypot(push[0], push[1]))) + " into a wall", person.position);
			}
		}
	}
	// Who rests on the edge of something with their feet beside it, in the air: a body is a sphere, and one that rests on the edge of a desk
	// or a log has its middle, and its feet, over the floor beside it (O38). Where it touches is so far aside that its way to it, from the
	// middle, leans more than about 25 degrees. Told of who so stands still for a second: one who walks over a ridge rests on its top
	// edge as they pass, and a fall goes by in less.
	if (state.tick % 60 == 0) {
		std::map<std::uint32_t, sim::Vector> onEdge;
		const auto inAir = [&](std::uint32_t who, const sim::Vector &feet, const std::string &name) {
			constexpr float kLeans = 0.9f, kGap = 0.4f, kPlayerRests = 5.05f;
			if (inAir_.contains(who)) {
				return;
			}
			const auto rest = ground_->support(feet[0], feet[2], feet[1] + 0.5f);
			if (!rest || rest->face || rest->normal[1] >= kLeans || std::abs(feet[1] - rest->feet) >= 1) {
				return;
			}
			// Beside an edge as high as the floor they stand on the floor, whatever the sphere touches; so too on a face right under
			// them as high as the feet, which the sphere's edge hides from a look below it (POLAND_MINE's teammate, seed 2).
			if (const auto below = ground_->support(feet[0], feet[2], rest->feet - 0.01f); below && rest->feet - below->feet < kGap) {
				return;
			}
			if (const auto on = ground_->stand(feet[0], feet[2], feet[1] + kGap); on && on->face && std::abs(feet[1] - on->feet) < kGap) {
				return;
			}
			// The game's player rests so on the edge of a desk from 2 to 5 beside it (re/gameplay-collision.md, "Edges are stood on, in the
			// air"); further than that was not seen.
			const float aside = sim::rules::kBody * std::sqrt(std::max(0.0f, 1 - rest->normal[1] * rest->normal[1]));
			if (who == sim::kNobody && aside <= kPlayerRests) {
				return;
			}
			onEdge[who] = feet;
			const auto before = onEdge_.find(who);
			if (before != onEdge_.end() && std::hypot(feet[0] - before->second[0], feet[2] - before->second[2]) < 1) {
				inAir_.insert(who);
				char what[64];
				std::snprintf(what, sizeof what, " rests on an edge %.1f beside their feet", static_cast<double>(aside));
				say(name + what, feet);
			}
		};
		if (state.player.grounded && !scene) {
			inAir(sim::kNobody, at, "the player");
		}
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			if (state.people[i].health > 0 && finite(state.people[i].position)) {
				inAir(static_cast<std::uint32_t>(i), state.people[i].position, state.people[i].name == mate_ && mate_ != 0 ? "the teammate" : "person " + std::to_string(i));
			}
		}
		onEdge_ = std::move(onEdge);
	}
	// Who is in the ground: the face right under them, where people stand (Ground::stand), is over their feet, within a step. Not an edge
	// that is over them where no face is under them: the game holds a person placed so at their group's height (re/people.md).
	// Told once for each, from 60 steps after the first look.
	if (state.tick % 60 == 0 && state.tick > *first_ + 60) {
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			const sim::Person &person = state.people[i];
			const auto who = static_cast<std::uint32_t>(i);
			if (person.health <= 0 || !finite(person.position) || inGround_.contains(who)) {
				continue;
			}
			const auto over = ground_->stand(person.position[0], person.position[2], person.position[1] + sim::rules::kClimb);
			if (over && over->face && over->feet > person.position[1] + 0.5f) {
				inGround_.insert(who);
				char what[64];
				std::snprintf(what, sizeof what, " is %.1f under the ground", static_cast<double>(over->feet - person.position[1]));
				say((person.name == mate_ && mate_ != 0 ? std::string("the teammate") : "person " + std::to_string(i)) + what, person.position);
			}
		}
	}
	// The teammate with no ground within 1 under their feet, not falling, as over a hole, off the level or deep in it: the game's teammate stands
	// on the collision mesh and a move with no ground under it is refused (gameplay-ai.md, "On edges, steps and walls"). Told once.
	if (const auto mate = mate_ == 0 ? state.people.end() : std::ranges::find(state.people, mate_, &sim::Person::name);
		mate != state.people.end() && !unground_ && mate->health > 0 && mate->fall >= 0 && finite(mate->position) && state.tick % 60 == 0 && state.tick > *first_ + 60) {
		const sim::Vector &m = mate->position;
		if (const auto rest = ground_->stand(m[0], m[2], m[1] + 0.5f); !rest || rest->feet < m[1] - 1) {
			unground_ = true;
			const auto over = ground_->stand(m[0], m[2], m[1] + kHighest);
			char what[96];
			if (over && over->feet > m[1] + 0.5f) {
				std::snprintf(what, sizeof what, "the teammate is %.1f under the ground, with none under them", static_cast<double>(over->feet - m[1]));
			} else {
				std::snprintf(what, sizeof what, "the teammate has no ground under them");
			}
			say(what, m);
		}
	}
	// The teammate who does not come, far from the player, for twenty seconds.
	const auto mate = mate_ == 0 ? state.people.end() : std::ranges::find(state.people, mate_, &sim::Person::name);
	if (mate != state.people.end() && mate->health > 0 && !scene) {
		const sim::Vector &m = mate->position;
		if (std::hypot(m[0] - mateAt_[0], m[2] - mateAt_[2]) > 2 || state.tick < mateSince_) {
			mateAt_ = m;
			mateSince_ = state.tick;
		} else if (state.tick - mateSince_ >= 1200 && std::hypot(m[0] - at[0], m[2] - at[2]) > 100) {
			// Not where the grid has no way to the player, as to where --fuzz-place puts them apart from where the mission begins: the
			// engine's teammate goes by the grid and stays.
			if (grid_ == nullptr || sim::wayTo(*grid_, *ground_, m, at)) {
				say("the teammate has not moved for 20 s, " + std::to_string(static_cast<int>(std::hypot(m[0] - at[0], m[2] - at[2]))) + " from the player", m);
			}
			mateSince_ = state.tick;
		}
		// The teammate who walks to and fro, far from the player, and in ten seconds is no nearer them nor 40 from where they began: as
		// POLAND_MINE's went along a wall the grid's way leads through, to one end and back (fuzz seed 2, --place), at a run of about 40
		// a second. One that follows a player going away goes further. Told once, until they come near again.
		const float gap = std::hypot(m[0] - at[0], m[2] - at[2]);
		if (gap <= 100) {
			paceSince_.reset();
			paced_ = false;
		} else if (!paceSince_ || state.tick < *paceSince_) {
			paceSince_ = state.tick;
			paceFrom_ = paceAt_ = m;
			paceGap_ = gap;
			walked_ = 0;
		} else {
			walked_ += std::hypot(m[0] - paceAt_[0], m[2] - paceAt_[2]);
			paceAt_ = m;
			if (state.tick - *paceSince_ >= 600) {
				const float went = std::hypot(m[0] - paceFrom_[0], m[2] - paceFrom_[2]);
				if (!paced_ && walked_ > 80 && went < 40 && gap > paceGap_ - 10 && (grid_ == nullptr || sim::wayTo(*grid_, *ground_, m, at))) {
					paced_ = true;
					say("the teammate walked " + std::to_string(static_cast<int>(walked_)) + " in 10 s and came no nearer, " + std::to_string(static_cast<int>(gap)) + " from the player", m);
				}
				paceSince_ = state.tick;
				paceFrom_ = m;
					paceGap_ = gap;
				walked_ = 0;
			}
		}
	}
	return out;
}

}  // namespace socom::apps::fuzz
