#include "formats/mission.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

#include "formats/names.h"
#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kSections = 0x1C, kHeader = 0x90;
enum Section : std::size_t { kObjectives = 1, kTasks = 2, kAreas = 3, kGroups = 4, kLineups = 5, kKinds = 6 };
constexpr std::size_t kObjective = 0xA0, kTask = 0xF0, kArea = 0x44, kGroup = 0x100, kLineup = 0x18, kKind = 0x38;
constexpr std::size_t kSlot = 0x3C;
constexpr std::uint32_t kKillOne = 1, kTake = 2, kRestrain = 3;  // kinds of task
constexpr std::uint32_t kIsLineup = 4, kIsNobody = 8;
constexpr std::size_t kNameLength = 16;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "mission: " + what}; }

std::string text(std::span<const std::byte> bytes, std::size_t at) {
	std::string out;
	for (std::size_t i = 0; i < kNameLength && bytes[at + i] != std::byte{0}; ++i) {
		out.push_back(static_cast<char>(bytes[at + i]));
	}
	return out;
}

class Reader {
public:
	explicit Reader(std::span<const std::byte> entry) : entry_(entry), budget_(entry.size() / 4) {}

	// Offsets of the records of a section.
	std::expected<std::vector<std::size_t>, Error> records(std::size_t section, std::size_t size) const {
		const std::size_t at = kSections + 16 * section, begin = le32(entry_, at), end = le32(entry_, at + 4);
		if (begin < kHeader || begin > end || end > entry_.size() || (end - begin) % size != 0) {
			return std::unexpected(corrupt("section"));
		}
		std::vector<std::size_t> out;
		for (std::size_t record = begin; record < end; record += size) {
			out.push_back(record);
		}
		return out;
	}

	// Words of a vector, which is in a record. All vectors together are no longer than the entry: hostile ones could share their words.
	std::expected<std::vector<std::size_t>, Error> words(std::size_t at) {
		auto out = node::readList(entry_, at);
		if (out && out->size() > budget_) {
			return std::unexpected(corrupt("vectors that share words"));
		}
		budget_ -= out ? out->size() : 0;
		return out;
	}

	// The vectors in a vector.
	std::expected<std::vector<std::vector<std::size_t>>, Error> nested(std::size_t at) {
		const std::size_t begin = le32(entry_, at), end = le32(entry_, at + 4);
		if (begin > end || end > entry_.size() || (end - begin) % 16 != 0) {
			return std::unexpected(corrupt("vector of vectors"));
		}
		std::vector<std::vector<std::size_t>> out;
		for (std::size_t i = begin; i < end; i += 16) {
			auto inner = words(i);
			// An empty one takes nothing of the budget, but time.
			if (!inner || budget_ == 0) {
				return std::unexpected(corrupt("vector"));
			}
			--budget_;
			out.push_back(std::move(*inner));
		}
		return out;
	}

	std::uint32_t word(std::size_t at) const { return le32(entry_, at); }

private:
	std::span<const std::byte> entry_;
	std::size_t budget_;
};

// Command equity and local influence in one word.
std::uint32_t earns(std::uint32_t word) { return word & 0xFFFF; }
std::int32_t influences(std::uint32_t word) { return static_cast<std::int16_t>(word >> 16); }

Mission::Amount amountOf(std::size_t word) { return {static_cast<std::uint32_t>(word & 0xFFFF), static_cast<std::uint32_t>(word >> 16 & 0xFFFF)}; }

}  // namespace

std::expected<Mission, Error> parseMission(std::span<const std::byte> entry) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	Reader in(entry);
	const auto objectives = in.records(kObjectives, kObjective), tasks = in.records(kTasks, kTask), areas = in.records(kAreas, kArea), groups = in.records(kGroups, kGroup),
			   lineups = in.records(kLineups, kLineup), kinds = in.records(kKinds, kKind);
	for (const auto *section : {&objectives, &tasks, &areas, &groups, &lineups, &kinds}) {
		if (!*section) {
			return std::unexpected(section->error());
		}
	}
	Mission out;
	for (const std::size_t at : *kinds) {
		std::vector<std::uint32_t> &types = out.kinds.emplace_back();
		// In a mission for one player just one of the three has names.
		for (const std::size_t vector : {at + 4, at + 0x14, at + 0x24}) {
			const auto names = in.words(vector);
			if (!names) {
				return std::unexpected(names.error());
			}
			for (const std::size_t name : *names) {
				types.push_back(static_cast<std::uint32_t>(name));
			}
		}
	}
	for (const std::size_t at : *lineups) {
		const auto pairs = in.words(at + 4);
		if (!pairs || pairs->size() % 2 != 0) {
			return std::unexpected(corrupt("line-up"));
		}
		std::vector<Mission::Part> &parts = out.lineups.emplace_back();
		for (std::size_t i = 0; i < pairs->size(); i += 2) {
			if ((*pairs)[i] >= out.kinds.size()) {
				return std::unexpected(corrupt("line-up of a kind that is not there"));
			}
			parts.push_back({(*pairs)[i], amountOf((*pairs)[i + 1])});
		}
	}
	for (const std::size_t at : *groups) {
		Mission::Group group{text(entry, at + 4), {}, {}, std::bit_cast<float>(in.word(at + 0xFC)), (in.word(at + 0x48) & 3) == 1, {in.word(at + 0x4C), in.word(at + 0x50), in.word(at + 0x54)}};
		// Two on the disc have the lowest there is, which the lowest floor is nearest to.
		constexpr float kLow = 1e5f;
		group.height = group.height == std::numeric_limits<float>::lowest() ? -kLow : group.height;
		if (!(std::abs(group.height) < 1e6f)) {
			return std::unexpected(corrupt("height of a group"));
		}
		const auto cells = in.words(at + 0x30);
		if (!cells) {
			return std::unexpected(cells.error());
		}
		for (const std::size_t cell : *cells) {
			group.cells.push_back({static_cast<std::uint16_t>(cell & 0xFFFF), static_cast<std::uint16_t>(cell >> 16)});
		}
		for (std::size_t i = 0; i < group.slots.size(); ++i) {
			const std::size_t from = at + 0x40 + kSlot * i;
			const std::uint32_t flags = in.word(from + 0x34);
			if ((flags & kIsNobody) != 0) {
				continue;
			}
			const bool lineup = (flags & kIsLineup) != 0;
			const std::uint32_t first = in.word(from);
			group.slots[i] = {lineup ? Mission::Slot::What::Lineup : Mission::Slot::What::Kind, first & 0xFFFF, {first >> 16, in.word(from + 4) & 0xFFFF}};
			if (group.slots[i].number >= (lineup ? out.lineups.size() : out.kinds.size())) {
				return std::unexpected(corrupt("group of people who are not there"));
			}
		}
		out.groups.push_back(std::move(group));
	}
	for (const std::size_t at : *areas) {
		const auto sets = in.nested(at + 0x10);
		if (!sets) {
			return std::unexpected(sets.error());
		}
		Mission::Area &area = out.areas.emplace_back();
		for (std::size_t i = 0; i < area.counts.size(); ++i) {
			area.counts[i] = in.word(at + 4 + 4 * i) & 0xFFFF;
		}
		for (const std::vector<std::size_t> &set : *sets) {
			for (const std::size_t group : set) {
				if (group >= out.groups.size()) {
					return std::unexpected(corrupt("area of a group that is not there"));
				}
				area.groups.push_back(group);
			}
		}
	}
	for (const std::size_t at : *tasks) {
		Mission::Task task{in.word(at + 0x78) & 31, in.word(at + 0xA4), in.word(at + 0x74), in.word(at + 0x6C), in.word(at + 0x7C), in.word(at + 0x80), in.word(at + 0x50) & 0xFFFF, {}, {}, earns(in.word(at)), influences(in.word(at))};
		constexpr std::uint32_t kTake = 2, kRestrain = 3;
		if (task.kind == kTake || task.kind == kRestrain) {
			task.points += earns(in.word(at + 0x44));
			task.influence += influences(in.word(at + 0x44));
		}
		const auto regions = in.words(at + 0x54);
		auto own = in.words(at + 0xD8);
		if (!regions || !own) {
			return std::unexpected(corrupt("task"));
		}
		if (std::ranges::any_of(*own, [&](std::size_t area) { return area >= out.areas.size(); })) {
			return std::unexpected(corrupt("task of an area that is not there"));
		}
		for (const std::size_t region : *regions) {
			task.regions.push_back(static_cast<std::uint32_t>(region));
		}
		task.areas = std::move(*own);
		out.tasks.push_back(std::move(task));
	}
	std::vector<std::array<std::uint32_t, 2>> names;  // of objectives: either may be used
	for (const std::size_t at : *objectives) {
		names.push_back({in.word(at + 0x8), in.word(at + 0x30)});
	}
	for (const std::size_t at : *objectives) {
		const auto before = in.words(at + 0x84);
		if (!before) {
			return std::unexpected(before.error());
		}
		std::vector<std::size_t> after;
		for (const std::size_t name : *before) {
			const auto found = std::ranges::find_if(names, [&](const std::array<std::uint32_t, 2> &one) { return one[0] == name || one[1] == name; });
			if (found == names.end()) {
				return std::unexpected(corrupt("objective after one that is not there"));
			}
			after.push_back(static_cast<std::size_t>(found - names.begin()));
		}
		const auto sets = in.nested(at + 0x60);
		if (!sets) {
			return std::unexpected(sets.error());
		}
		constexpr std::uint32_t kSecondary = 1, kBonus = 0x10, kLast = 8;          // of word 44
		constexpr std::uint32_t kStarts = 2, kPossible = 4, kNotYet = 0x20;  // of word 98
		const std::uint32_t flags = in.word(at + 0x44), more = in.word(at + 0x98);
		const bool fromStart = (more & kStarts) != 0 && (more & kNotYet) == 0 && after.empty();
		out.objectives.push_back({in.word(at + 0x30), in.word(at + 0x38), in.word(at + 0x7C), in.word(at + 0x34), (more & kPossible) != 0, (flags & (kSecondary | kBonus)) == 0, (flags & kLast) != 0, fromStart, std::move(after), *sets, earns(in.word(at + 0x80)), influences(in.word(at + 0x80)), amountOf(in.word(at)), (flags & kBonus) != 0});
		for (const std::vector<std::size_t> &set : *sets) {
			std::vector<Mission::Single> singles;
			for (const std::size_t number : set) {
				if (number >= tasks->size()) {
					return std::unexpected(corrupt("objective of a task that is not there"));
				}
				const std::size_t task = (*tasks)[number];
				if (const std::uint32_t kind = in.word(task + 0x78) & 31; kind != kKillOne && kind != kTake && kind != kRestrain) {
					continue;
				}
				const Mission::Single single{number, in.word(task + 0x50) & 0xFFFF, in.word(task + 0x14) & 0xFFFF};
				if (single.group >= out.groups.size() || single.kind >= out.kinds.size()) {
					return std::unexpected(corrupt("task of somebody who is not there"));
				}
				singles.push_back(single);
			}
			if (!singles.empty()) {
				out.singles.push_back(std::move(singles));
			}
		}
	}
	return out;
}

std::expected<float, Error> parseConcealment(std::span<const std::byte> entry) {
	constexpr std::size_t kRecord = 0x44;
	constexpr float kMost = 1000;
	if (!node::fits(entry, kRecord, 4)) {
		return std::unexpected(corrupt("settings shorter than their header"));
	}
	const std::size_t at = le32(entry, kRecord);
	if (!node::fits(entry, at, 4)) {
		return std::unexpected(corrupt("settings outside the entry"));
	}
	const float value = std::bit_cast<float>(le32(entry, at));
	if (!(std::abs(value) <= kMost)) {
		return std::unexpected(corrupt("a level's concealment that is no sensible number"));
	}
	return value;
}

std::expected<std::vector<Mission::Named>, Error> parseNamed(std::span<const std::byte> entry) {
	constexpr std::size_t kRecords = 0x14, kRecord = 0x1BC, kLongName = 32;
	if (entry.size() < kRecords) {
		return std::unexpected(corrupt("named characters shorter than their header"));
	}
	const std::size_t begin = le32(entry, 0), end = le32(entry, 4);
	if (begin != kRecords || end < begin || end > entry.size() || (end - begin) % kRecord != 0) {
		return std::unexpected(corrupt("named characters"));
	}
	std::vector<Mission::Named> out;
	for (std::size_t at = begin; at < end; at += kRecord) {
		std::string name;
		for (std::size_t i = 0; i < kLongName && entry[at + i] != std::byte{0}; ++i) {
			name.push_back(static_cast<char>(entry[at + i]));
		}
		Mission::Named one{nameHash(name), le32(entry, at + 0x24), text(entry, at + 0x38), {}, le32(entry, at + 0x54), le32(entry, at + 0x13C)};
		for (std::size_t axis = 0; axis < 3; ++axis) {
			one.position[axis] = std::bit_cast<float>(le32(entry, at + 0x48 + 4 * axis));
			if (!(std::abs(one.position[axis]) < 1e6f)) {
				return std::unexpected(corrupt("place of a named character"));
			}
		}
		out.push_back(std::move(one));
	}
	return out;
}

std::expected<Regions, Error> parseRegions(std::span<const std::byte> entry) { return readRegions(entry, {}); }

std::expected<Regions, Error> readRegions(std::span<const std::byte> entry, RegionsLayout layout) {
	constexpr std::size_t kMaps = 0x48, kMap = 0x20, kRegion = 0x20, kMostMaps = 64, kRoute = 0x20, kPoint = 12, kPlaces = 0x20, kPlace = 28, kRegions = 0x50;
	constexpr std::uint32_t kMarked = 0x100;
	if (entry.size() < kMaps) {
		return std::unexpected(corrupt("regions shorter than their header"));
	}
	const std::size_t top = le32(entry, 0), begin = le32(entry, 0x28), end = le32(entry, 0x2C);
	if (begin != kMaps || end < begin || end > entry.size() || (end - begin) % kMap != 0 || (end - begin) / kMap > kMostMaps) {
		return std::unexpected(corrupt("maps"));
	}
	const std::size_t count = (end - begin) / kMap;
	if (!node::fits(entry, top, 0x14 + 4 * count) || le32(entry, top) != count) {
		return std::unexpected(corrupt("number of maps"));
	}
	Regions out;
	std::size_t budget = entry.size() / kRegion, routeBudget = entry.size() / kRoute, pointBudget = entry.size() / kPoint, placeBudget = entry.size() / kPlace;
	for (std::size_t i = 0; i < count; ++i) {
		Regions::Map map;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			map.low[axis] = std::bit_cast<float>(le32(entry, begin + kMap * i + 8 + 4 * axis));
			map.high[axis] = std::bit_cast<float>(le32(entry, begin + kMap * i + 0x14 + 4 * axis));
			if (!(std::abs(map.low[axis]) < 1e6f) || !(std::abs(map.high[axis]) < 1e6f)) {
				return std::unexpected(corrupt("box of a map"));
			}
		}
		out.maps.push_back(map);
		const std::size_t list = le32(entry, top + 0x14 + 4 * i);
		if (!node::fits(entry, list, std::max<std::size_t>(layout.routes, kRegions) + 8)) {
			return std::unexpected(corrupt("map outside the entry"));
		}
		const std::size_t first = le32(entry, list + kRegions), last = le32(entry, list + kRegions + 4);
		if (first > last || last > entry.size() || (last - first) % kRegion != 0 || (last - first) / kRegion > budget) {
			return std::unexpected(corrupt("regions"));
		}
		budget -= (last - first) / kRegion;
		for (std::size_t at = first; at < last; at += kRegion) {
			const std::uint32_t number = le32(entry, at), across = le32(entry, at + 4);
			if ((number & 63) != i) {
				return std::unexpected(corrupt("region of another map"));
			}
			out.regions.push_back({text(entry, at + 0x10), number, i, {number >> 6 & 0x1FFF, number >> 19}, {across & 0xFFFF, across >> 16}});
		}
		const std::size_t place = le32(entry, list + kPlaces), placesEnd = le32(entry, list + kPlaces + 4);
		if (place > placesEnd || placesEnd > entry.size() || (placesEnd - place) % kPlace != 0 || (placesEnd - place) / kPlace > placeBudget) {
			return std::unexpected(corrupt("places"));
		}
		placeBudget -= (placesEnd - place) / kPlace;
		for (std::size_t at = place; at < placesEnd; at += kPlace) {
			const std::uint32_t cell = le32(entry, at);
			const float y = std::bit_cast<float>(le32(entry, at + 4));
			if (!(std::abs(y) < 1e6f)) {
				return std::unexpected(corrupt("height of a place"));
			}
			const auto middle = [](std::uint32_t number) { return (static_cast<float>(number) + 0.5f) * Regions::kCell; };
			out.places.push_back({text(entry, at + 8), i, {map.low[0] + middle(cell >> 6 & 0x1FFF), y, map.low[2] + middle(cell >> 19)}, (le32(entry, at + 24) & kMarked) != 0});
		}
		const std::size_t route = le32(entry, list + layout.routes), routesEnd = le32(entry, list + layout.routes + 4);
		if (route > routesEnd || routesEnd > entry.size() || (routesEnd - route) % kRoute != 0 || (routesEnd - route) / kRoute > routeBudget) {
			return std::unexpected(corrupt("routes"));
		}
		routeBudget -= (routesEnd - route) / kRoute;
		for (std::size_t at = route; at < routesEnd; at += kRoute) {
			const std::size_t from = le32(entry, at + 0x10), to = le32(entry, at + 0x14);
			if (from > to || to > entry.size() || (to - from) % kPoint != 0 || (to - from) / kPoint > pointBudget) {
				return std::unexpected(corrupt("points of a route"));
			}
			pointBudget -= (to - from) / kPoint;
			Regions::Route &one = out.routes.emplace_back(Regions::Route{le32(entry, at), i, {}});
			for (std::size_t point = from; point < to; point += kPoint) {
				// A cell and tenths of it.
				const std::uint32_t cell = le32(entry, point), part = le32(entry, point + 4);
				const auto where = [](std::uint32_t whole, std::uint32_t tenths) { return (static_cast<float>(whole) + static_cast<float>(tenths) / 10) * Regions::kCell; };
				one.points.push_back({map.low[0] + where(cell >> 6 & 0x1FFF, part & 15), map.low[2] + where(cell >> 19, part >> 4 & 15)});
			}
		}
	}
	return out;
}

}  // namespace socom::formats
