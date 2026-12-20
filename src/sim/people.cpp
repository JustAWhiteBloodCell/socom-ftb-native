#include "sim/people.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <string>
#include <string_view>

#include "formats/names.h"
#include "sim/ai_way.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

using formats::Mission;

constexpr float kOver = 1.5f;  // ours: how far above their group's height people settle, more than the 1.1 seen

// SplitMix64: the same on every machine.
class Random {
public:
	explicit Random(std::uint64_t seed) : state_(seed) {}
	// Below a number, which is not 0 and small enough that the remainder does not matter.
	std::size_t below(std::size_t end) {
		state_ += 0x9E3779B97F4A7C15;
		std::uint64_t z = state_;
		z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9;
		z = (z ^ z >> 27) * 0x94D049BB133111EB;
		return static_cast<std::size_t>((z ^ z >> 31) % end);
	}
	std::size_t of(const Mission::Amount &amount) { return amount.least + below(std::size_t{amount.more} + 1); }
	template <typename T>
	std::vector<T> mixed(std::vector<T> values) {
		for (std::size_t i = values.size(); i > 1; --i) {
			std::swap(values[i - 1], values[below(i)]);
		}
		return values;
	}

private:
	std::uint64_t state_;
};

// Of the slot that people are made as.
constexpr std::uint32_t kRestrained = 3;  // a kind of task
constexpr std::string_view kVipGroup = "gr_VIP_";
constexpr std::uint32_t kVipTeam = 1u << 25;
constexpr std::array<std::uint32_t, 3> kSides{kEnemy, 0xD4000000, kFriend | 0x04000000};

class Crowd {
public:
	Crowd(const Mission &mission, const formats::Regions &regions, const Ground &ground, std::uint64_t seed, const formats::AiGrid &ways) : mission_(&mission), regions_(&regions), ground_(&ground), ways_(&ways), random_(seed) {}

	// Puts people of these kinds into a group.
	void put(std::size_t number, const std::vector<std::size_t> &kinds, std::uint32_t side) {
		const Mission::Group &group = mission_->groups[number];
		std::vector<Vector> places;
		for (const auto &cell : random_.mixed(group.cells)) {
			if (places.size() == kinds.size()) {
				break;
			}
			if (const auto place = standingPlace(group, cell, *regions_, *ground_)) {
				places.push_back(*place);
			}
		}
		for (std::size_t i = 0; i < places.size() && people.size() < kMostPeople; ++i) {
			const std::vector<std::uint32_t> &types = mission_->kinds[kinds[i]];
			if (types.empty()) {
				continue;
			}
			Person person;
			person.name = formats::nameHash(group.name + "_Dyn_" + std::to_string(i));
			person.type = types[random_.below(types.size())];
			person.position = places[i];
			// One of eight ways.
			person.yaw = rules::kHalfTurn - static_cast<float>(random_.below(8)) * rules::kHalfTurn / 4;
			if (group.patrols) {
				findRoute(group, person);
			}
			person.side = side;
			people.push_back(person);
		}
	}

	std::vector<std::size_t> members(const Mission::Slot &slot) {
		std::vector<std::size_t> out;
		const std::size_t times = slot.what == Mission::Slot::What::Nobody ? 0 : std::min(random_.of(slot.amount), kMostPeople);
		for (std::size_t i = 0; i < times && out.size() < kMostPeople; ++i) {
			if (slot.what == Mission::Slot::What::Kind) {
				out.push_back(slot.number);
				continue;
			}
			for (const Mission::Part &part : mission_->lineups[slot.number]) {
				out.resize(std::min(out.size() + random_.of(part.amount), kMostPeople), part.kind);
			}
		}
		return out;
	}

	// One of those that the group names, or that of the nearest point that there is a straight way to.
	void findRoute(const Mission::Group &group, Person &person) {
		const auto &routes = regions_->routes;
		std::vector<std::size_t> named;
		for (const std::uint32_t name : group.routes) {
			const auto found = std::ranges::find(routes, name, &formats::Regions::Route::name);
			if (name != 0 && found != routes.end()) {
				named.push_back(static_cast<std::size_t>(found - routes.begin()));
			}
		}
		std::optional<std::size_t> only = named.empty() ? std::nullopt : std::optional(named[random_.below(named.size())]);
		float best = std::numeric_limits<float>::max();
		for (std::size_t i = 0; i < routes.size(); ++i) {
			if (only && i != *only) {
				continue;
			}
			for (std::size_t k = 0; k < routes[i].points.size(); ++k) {
				const auto &to = routes[i].points[k];
				const float far = std::hypot(to[0] - person.position[0], to[1] - person.position[2]);
				if (far < best && (only || (routes[i].map < ways_->maps.size() && clearOver(ways_->maps[routes[i].map], person.position, to)))) {
					best = far;
					person.mind.route = static_cast<std::uint32_t>(i);
					person.mind.point = static_cast<std::uint32_t>(k);
				}
			}
		}
	}

	std::vector<Person> people;
	Random &random() { return random_; }

private:
	const Mission *mission_;
	const formats::Regions *regions_;
	const Ground *ground_;
	const formats::AiGrid *ways_;
	Random random_;
};

}  // namespace

std::vector<bool> tasksThere(const Mission &mission, std::uint64_t seed) {
	constexpr std::uint32_t kKill = 11, kBeThere = 12;
	Random random(seed ^ 0x7461736B73ull);
	std::vector<bool> out(mission.tasks.size(), true);
	for (const Mission::Objective &objective : mission.objectives) {
		const bool dealt = std::ranges::none_of(objective.sets, [&](const std::vector<std::size_t> &set) {
			return std::ranges::any_of(set, [&](std::size_t task) { return mission.tasks[task].kind == kKill || mission.tasks[task].kind == kBeThere; });
		});
		std::size_t left = random.of(objective.amount);
		if (!dealt || left == 0) {
			continue;
		}
		// One to a set, round and round, as long as there are any.
		std::vector<std::vector<std::size_t>> sets = random.mixed(objective.sets);
		for (std::vector<std::size_t> &set : sets) {
			set = random.mixed(std::move(set));
			for (const std::size_t task : set) {
				out[task] = false;
			}
		}
		for (bool some = true; some && left > 0;) {
			some = false;
			for (std::vector<std::size_t> &set : sets) {
				if (left > 0 && !set.empty()) {
					out[set.back()] = true;
					set.pop_back();
					--left;
					some = true;
				}
			}
		}
	}
	return out;
}

Mission makeUp(Mission all, std::uint64_t seed) {
	constexpr std::uint32_t kKillOne = 1, kTake = 2, kRestrain = 3, kPickUp = 5, kPhotograph = 6, kPutOut = 7, kDemolish = 8, kKill = 11;
	constexpr std::size_t kMostPrimary = 2, kMostSecondary = 3;
	enum class Role : std::uint8_t { None, Primary, Secondary, Bonus, WayOut };
	Random random(seed);
	// After the way out come the same once more, of another kind of game.
	const auto wayOut = static_cast<std::size_t>(std::ranges::find_if(all.objectives, [](const Mission::Objective &one) { return one.last; }) - all.objectives.begin());
	std::vector<Role> roles(all.objectives.size(), Role::None);
	std::vector<std::size_t> first, second, small, people;  // what can be primary, secondary, and is a bonus; and the first two, which are never both
	for (std::size_t i = 0; i < wayOut && wayOut < all.objectives.size(); ++i) {
		const Mission::Objective &objective = all.objectives[i];
		// What all of them are, but for the one that a joke is about, which does not start by itself.
		const bool joke = !objective.fromStart && objective.primary;
		const auto has = [&](std::uint32_t kind) {
			return std::ranges::any_of(objective.sets, [&](const std::vector<std::size_t> &set) { return std::ranges::any_of(set, [&](std::size_t task) { return all.tasks[task].kind == kind; }); });
		};
		if (joke) {
			continue;
		}
		if (!objective.primary) {
			small.push_back(i);
		} else if (has(kKillOne) || has(kTake)) {
			people.push_back(i);
		} else if (has(kPickUp) || has(kPhotograph) || has(kKill)) {
			second.push_back(i);
		} else if (has(kRestrain) || has(kPutOut) || has(kDemolish)) {
			first.push_back(i);
		}
	}
	if (!people.empty()) {
		first.push_back(people[random.below(people.size())]);
	}
	const std::size_t primaries = 1 + random.below(kMostPrimary);
	for (const std::size_t i : random.mixed(first)) {
		if (static_cast<std::size_t>(std::ranges::count(roles, Role::Primary)) < primaries) {
			roles[i] = Role::Primary;
		}
	}
	// Who is to be rescued, and what is to be sabotaged, the second of what is put out of use, can be any.
	std::size_t sabotage = all.objectives.size(), putOut = 0;
	for (const std::size_t i : first) {
		const auto &sets = all.objectives[i].sets;
		const std::uint32_t kind = sets.empty() || sets.front().empty() ? 0 : all.tasks[sets.front().front()].kind;
		if (kind == kRestrain) {
			second.push_back(i);
		} else if (kind == kPutOut && ++putOut == 2) {
			sabotage = i;
		}
	}
	if (sabotage < all.objectives.size()) {
		second.push_back(sabotage);
	}
	std::size_t left = random.below(kMostSecondary + 1);
	for (const std::size_t i : random.mixed(second)) {
		const bool photos = std::ranges::any_of(all.objectives[i].sets, [&](const std::vector<std::size_t> &set) { return std::ranges::any_of(set, [&](std::size_t task) { return all.tasks[task].kind == kPhotograph || all.tasks[task].kind == kKill; }); });
		if (roles[i] != Role::None) {
			continue;
		}
		if (left > 0) {
			roles[i] = Role::Secondary;
			--left;
		} else if (!photos) {
			roles[i] = Role::Bonus;
		}
	}
	for (const std::size_t i : small) {
		roles[i] = Role::Bonus;
	}
	if (wayOut < all.objectives.size()) {
		roles[wayOut] = Role::WayOut;
	}
	std::vector<bool> there(all.tasks.size(), false);
	std::vector<std::size_t> primary;
	for (std::size_t i = 0; i < all.objectives.size(); ++i) {
		Mission::Objective &objective = all.objectives[i];
		if (roles[i] == Role::None) {
			objective.variable = objective.active = objective.possible = objective.then = 0;
			objective.primary = objective.last = objective.fromStart = objective.possibleFromStart = objective.bonus = false;
			objective.sets.clear();
			objective.after.clear();
			continue;
		}
		objective.primary = roles[i] == Role::Primary || roles[i] == Role::WayOut;
		objective.bonus = roles[i] == Role::Bonus;
		objective.fromStart = roles[i] == Role::Primary || roles[i] == Role::Secondary;
		objective.possibleFromStart = roles[i] != Role::WayOut;
		if (roles[i] == Role::Primary) {
			primary.push_back(i);
		}
	}
	// The others of their tasks are not there at all.
	const std::vector<bool> dealt = tasksThere(all, seed);
	for (Mission::Objective &objective : all.objectives) {
		for (std::vector<std::size_t> &set : objective.sets) {
			std::erase_if(set, [&](std::size_t task) { return !dealt[task]; });
			for (const std::size_t task : set) {
				there[task] = true;
			}
		}
		objective.amount = {};
	}
	if (wayOut < all.objectives.size()) {
		all.objectives[wayOut].after = primary;
	}
	for (std::size_t i = 0; i < all.tasks.size(); ++i) {
		if (!there[i]) {
			all.tasks[i].variable = all.tasks[i].script = all.tasks[i].then = 0;
		}
	}
	// People of tasks that are not there are not either, and those of two objectives are there once.
	std::vector<std::vector<Mission::Single>> singles;
	for (const std::vector<Mission::Single> &set : all.singles) {
		for (const Mission::Single &one : set) {
			if (there[one.task]) {
				there[one.task] = false;
				singles.push_back({one});
			}
		}
	}
	all.singles = std::move(singles);
	all.madeUp = true;
	return all;
}

std::optional<Vector> standingPlace(const Mission::Group &group, const std::array<std::uint16_t, 2> &cell, const formats::Regions &regions, const Ground &ground) {
	// The last of the name: some have two.
	const auto reversed = std::views::reverse(regions.regions);
	const auto region = std::ranges::find(reversed, group.name, &formats::Regions::Region::name);
	if (region == reversed.end() || region->map >= regions.maps.size()) {
		return std::nullopt;
	}
	const formats::Regions::Map &map = regions.maps[region->map];
	const auto middle = [&](std::size_t axis, std::size_t i) { return map.low[axis] + (static_cast<float>(region->first[i] + cell[i]) + 0.5f) * formats::Regions::kCell; };
	const float x = middle(0, 0), z = middle(2, 1);
	// The game holds its people at their group's height, over the floor, until they settle onto the highest floor below it, never more
	// than about 1 above it (docs/re/people.md). Without such a floor, as over water that carries boats or where the floor has no
	// collision, they stay as high as the group is.
	const auto support = ground.stand(x, z, group.height + kOver);
	if (!support) {
		return Vector{x, group.height, z};
	}
	// Nor on an edge, nor in a wall: of the game's 143 people at cells none stood so, and the engine put RIVERBED's thirtieth 6.5
	// into a sloped wall 21 under its group (ours; docs/re/people.md).
	const Vector feet{x, support->feet, z};
	if (const auto push = ground.clear(feet); !support->face || std::hypot(push[0], push[1]) > rules::kBeside / 2) {
		return std::nullopt;
	}
	return feet;
}

formats::Placing placingOf(const Mission::Named &one, const formats::Regions &regions) {
	const auto place = std::ranges::find(regions.places, one.place, &formats::Regions::Place::name);
	return {place != regions.places.end() && !one.place.empty() ? place->position : one.position, rules::kHalfTurn - static_cast<float>(one.way % 8) * rules::kHalfTurn / 4};
}

std::vector<Person> populate(const Mission &mission, const formats::Regions &regions, const Ground &ground, std::uint64_t seed, const formats::AiGrid &ways) {
	Crowd crowd(mission, regions, ground, seed, ways);
	for (const Mission::Area &area : mission.areas) {
		const std::vector<std::size_t> groups = crowd.random().mixed(area.groups);
		std::size_t next = 0;
		for (std::size_t slot = 0; slot < area.counts.size(); ++slot) {
			for (std::uint32_t i = 0; i < area.counts[slot] && next < groups.size(); ++i, ++next) {
				crowd.put(groups[next], crowd.members(mission.groups[groups[next]].slots[slot]), kSides[slot]);
			}
		}
	}
	const std::vector<bool> dealt = tasksThere(mission, seed);
	for (const std::vector<Mission::Single> &set : mission.singles) {
		for (const Mission::Single &single : set) {
			if (single.task >= dealt.size() || dealt[single.task]) {
				// Who is to be restrained is a civilian, as far as was seen, and who is to be taken an enemy; the target of a VIP group
				// also of team 25 (missions-ftb1.md, Team counts, and who lives).
				const bool civilian = single.task < mission.tasks.size() && mission.tasks[single.task].kind == kRestrained;
				const bool vip = single.group < mission.groups.size() && mission.groups[single.group].name.starts_with(kVipGroup);
				crowd.put(single.group, {single.kind}, civilian ? kSides[1] : vip ? kSides[0] | kVipTeam : kSides[0]);
			}
		}
	}
	for (std::size_t i = mission.team.count; i < mission.named.size() && crowd.people.size() < kMostPeople; ++i) {
		const Mission::Named &one = mission.named[i];
		const formats::Placing there = placingOf(one, regions);
		const auto support = ground.stand(there.position[0], there.position[2], there.position[1] + rules::kClimb);
		Person person;
		person.name = one.name;
		person.type = one.type;
		person.position = {there.position[0], support ? support->feet : there.position[1], there.position[2]};
		person.yaw = there.heading;
		person.side = one.side | ((one.side & kFriend) != 0 ? kWithFriends : 0);
		crowd.people.push_back(person);
	}
	return std::move(crowd.people);
}

}  // namespace socom::sim
