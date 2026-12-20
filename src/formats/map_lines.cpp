#include "formats/map_lines.h"

#include <cmath>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kBoxes = 0x28, kBox = 0x20, kMostMaps = 64, kList = 0x14, kAfterRoutes = 0x40, kLine = 0x18, kPoint = 8;
constexpr float kCell = 10;
constexpr std::uint32_t kType = 0xF, kFilled = 0x2000;
constexpr std::size_t kObjectives = 0x2C, kTasks = 0x3C, kObjective = 0xA0, kTask = 0xF0;
// Of objectives, and of tasks, whose texts are there instead where a set is one task.
constexpr std::size_t kTitle = 0x0C, kDescription = 0x18, kAt = 0x3C, kFlags = 0x44, kAreas = 0x48, kSets = 0x60, kTaskTitle = 0x80, kTaskDescription = 0x8C;
constexpr std::uint32_t kSecondary = 1;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "tactical map: " + what}; }

}  // namespace

std::expected<std::vector<LineMap>, Error> parseLineMaps(std::span<const std::byte> entry) { return readLineMaps(entry, RegionsLayout{}); }

std::expected<std::vector<LineMap>, Error> readLineMaps(std::span<const std::byte> entry, RegionsLayout layout) {
	const std::size_t linesAt = layout.routes + kAfterRoutes;
	if (entry.size() < kBoxes + 8) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t top = le32(entry, 0), begin = le32(entry, kBoxes), end = le32(entry, kBoxes + 4);
	if (begin > end || end > entry.size() || (end - begin) % kBox != 0 || (end - begin) / kBox > kMostMaps) {
		return std::unexpected(corrupt("boxes"));
	}
	const std::size_t count = (end - begin) / kBox;
	if (!node::fits(entry, top, kList + 4 * count) || le32(entry, top) != count) {
		return std::unexpected(corrupt("number of maps"));
	}
	std::vector<LineMap> out;
	// Hostile lines could share their points.
	std::size_t budget = entry.size() / kPoint, lineBudget = entry.size() / kLine;
	for (std::size_t i = 0; i < count; ++i) {
		const auto word = [&](std::size_t k) { return std::bit_cast<float>(le32(entry, begin + kBox * i + 4 * k)); };
		LineMap map{{word(2), word(4)}, {word(5), word(7)}, {}};
		for (const float v : {map.low[0], map.low[1], map.high[0], map.high[1]}) {
			if (!(std::abs(v) < 1e6f)) {
				return std::unexpected(corrupt("box"));
			}
		}
		const std::size_t at = le32(entry, top + kList + 4 * i);
		if (!node::fits(entry, at, linesAt + 8)) {
			return std::unexpected(corrupt("map outside the entry"));
		}
		const std::size_t first = le32(entry, at + linesAt), last = le32(entry, at + linesAt + 4);
		if (first > last || last > entry.size() || (last - first) % kLine != 0 || (last - first) / kLine > lineBudget) {
			return std::unexpected(corrupt("lines"));
		}
		lineBudget -= (last - first) / kLine;
		for (std::size_t line = first; line < last; line += kLine) {
			const std::size_t from = le32(entry, line), to = le32(entry, line + 4);
			const std::uint32_t how = le32(entry, line + 0x10);
			if (from > to || to > entry.size() || (to - from) % kPoint != 0 || (to - from) / kPoint > budget) {
				return std::unexpected(corrupt("points"));
			}
			budget -= (to - from) / kPoint;
			MapLine one{static_cast<std::uint8_t>(how & kType), (how & kFilled) != 0, how >> 5 & 0xFF, {}};
			for (std::size_t point = from; point < to; point += kPoint) {
				// A cell, as of a region, and how many tenths of it.
				const std::uint32_t cell = le32(entry, point), part = le32(entry, point + 4);
				const auto along = [](std::uint32_t cells, std::uint32_t tenths) { return (static_cast<float>(cells) + static_cast<float>(tenths) / 10) * kCell; };
				one.points.push_back({map.low[0] + along(cell >> 6 & 0x1FFF, part & 15), map.low[1] + along(cell >> 19, part >> 4 & 15)});
			}
			map.lines.push_back(std::move(one));
		}
		out.push_back(std::move(map));
	}
	return out;
}

std::expected<std::vector<ObjectiveText>, Error> parseObjectiveTexts(std::span<const std::byte> entry) {
	if (entry.size() < kTasks + 8) {
		return std::unexpected(corrupt("a mission shorter than its header"));
	}
	const std::size_t first = le32(entry, kObjectives), last = le32(entry, kObjectives + 4), tasks = le32(entry, kTasks), tasksEnd = le32(entry, kTasks + 4);
	if (first > last || last > entry.size() || (last - first) % kObjective != 0 || tasks > tasksEnd || tasksEnd > entry.size() || (tasksEnd - tasks) % kTask != 0) {
		return std::unexpected(corrupt("objectives"));
	}
	std::vector<ObjectiveText> out;
	for (std::size_t at = first; at < last; at += kObjective) {
		ObjectiveText one{le32(entry, at + kTitle), le32(entry, at + kDescription), (le32(entry, at + kFlags) & kSecondary) != 0, 1, {}, {}};
		const auto areas = node::readList(entry, at + kAreas);
		if (!areas) {
			return std::unexpected(corrupt("areas of an objective"));
		}
		one.areas.assign(areas->begin(), areas->end());
		one.at = {std::bit_cast<float>(le32(entry, at + kAt)), std::bit_cast<float>(le32(entry, at + kAt + 4))};
		if (!(std::abs(one.at[0]) < 1e6f) || !(std::abs(one.at[1]) < 1e6f)) {
			return std::unexpected(corrupt("place of an objective"));
		}
		const std::size_t sets = le32(entry, at + kSets), setsEnd = le32(entry, at + kSets + 4);
		if (sets > setsEnd || setsEnd > entry.size() || (setsEnd - sets) % 16 != 0) {
			return std::unexpected(corrupt("sets"));
		}
		one.parts = (setsEnd - sets) / 16;
		if (sets < setsEnd) {
			const auto task = node::readList(entry, sets);
			if (!task) {
				return std::unexpected(corrupt("set"));
			}
			if (!task->empty() && task->front() < (tasksEnd - tasks) / kTask) {
				const std::size_t its = tasks + kTask * task->front();
				const std::uint32_t title = le32(entry, its + kTaskTitle), description = le32(entry, its + kTaskDescription);
				one.title = title != 0 ? title : one.title;
				one.description = description != 0 ? description : one.description;
			}
		}
		out.push_back(std::move(one));
	}
	return out;
}

}  // namespace socom::formats
