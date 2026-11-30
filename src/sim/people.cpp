#include "sim/people.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <string>

#include "formats/names.h"
#include "sim/ai_way.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

using formats::Mission;

constexpr int kMostFloors = 64;
constexpr float kAbove = 10;  // a box can end right at the ground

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
constexpr std::array<std::uint32_t, 3> kSides{kEnemy, 0xD4000000, kFriend | 0x04000000};
constexpr std::uint32_t kWithFriends = 0x04000000;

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
	// The floor that is nearest to the group's height.
	std::optional<float> best;
	float highest = map.high[1] + kAbove;
	for (int i = 0; i < kMostFloors; ++i) {
		const auto support = ground.support(x, z, highest);
		if (!support) {
			break;
		}
		if (!best || std::abs(support->feet - group.height) < std::abs(*best - group.height)) {
			best = support->feet;
		}
		highest = support->feet - 1;
	}
	// Without any, as over water that carries boats, as high as the group is.
	return Vector{x, best.value_or(group.height), z};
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
	// One of each set: how many of them the game takes is not known.
	for (const std::vector<Mission::Single> &set : mission.singles) {
		if (!set.empty()) {
			const Mission::Single &single = set[crowd.random().below(set.size())];
			crowd.put(single.group, {single.kind}, kEnemy);  // those with nothing in their hands are none all the same
		}
	}
	for (std::size_t i = Mission::kTeams; i < mission.named.size() && crowd.people.size() < kMostPeople; ++i) {
		const Mission::Named &one = mission.named[i];
		const formats::Placing there = placingOf(one, regions);
		const auto support = ground.support(there.position[0], there.position[2], there.position[1] + rules::kClimb);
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
