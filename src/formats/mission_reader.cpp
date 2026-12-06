#include "formats/mission_reader.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

#include "formats/bytes.h"
#include "formats/names.h"
#include "formats/zrdr.h"

namespace socom::formats {

namespace {

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "objective list: " + what}; }

// Flags whose presence makes an objective other than primary. docs/re/missions-ftb1.md
constexpr std::array<std::string_view, 4> kNotPrimary{"ISSECONDARY", "ISBONUS", "ISCROSSTALK", "ISSUB_OBJECTIVE"};

const std::string *textOf(const Zrdr &tree, const ZrdrNode &node) {
	return node.kind() == ZrdrNode::Kind::String && node.string < tree.strings.size() ? &tree.strings[node.string] : nullptr;
}

std::expected<Mission::Objective, Error> objectiveOf(const Zrdr &tree, const ZrdrNode &list) {
	if (list.kind() != ZrdrNode::Kind::List || list.children.size() % 2 != 0) {
		return std::unexpected(corrupt("an objective that is not keys and their values"));
	}
	Mission::Objective out;
	bool named = false, other = false;
	for (std::size_t i = 0; i < list.children.size(); i += 2) {
		const std::string *key = textOf(tree, list.children[i]);
		const ZrdrNode &values = list.children[i + 1];
		if (key == nullptr || values.kind() != ZrdrNode::Kind::List) {
			return std::unexpected(corrupt("a key that is not a text with a list after it"));
		}
		if (*key == "VALVE") {
			const std::string *name = values.children.size() == 1 ? textOf(tree, values.children.front()) : nullptr;
			if (name == nullptr || name->empty() || named) {
				return std::unexpected(corrupt("a VALVE that is not one name"));
			}
			// As written: FTB1's scripts hash the name without lower-casing it, unlike FTB2's.
			out.variable = nameHash(*name);
			named = true;
		}
		other = other || std::ranges::contains(kNotPrimary, *key);
		out.bonus = out.bonus || *key == "ISBONUS";
	}
	if (!named) {
		return std::unexpected(corrupt("an objective without its VALVE"));
	}
	out.primary = !other;
	return out;
}

// Text of at most `length` bytes, ended by a zero or by the room.
std::string textAt(std::span<const std::byte> bytes, std::size_t at, std::size_t length) {
	std::string out;
	for (std::size_t i = 0; i < length && bytes[at + i] != std::byte{0}; ++i) {
		out.push_back(static_cast<char>(bytes[at + i]));
	}
	return out;
}

}  // namespace

std::expected<std::vector<Mission::Named>, Error> NamedMsnv1bc::read(std::span<const std::byte> entry) const { return parseNamed(entry); }

std::expected<std::vector<Mission::Named>, Error> NamedMsnv1a0::read(std::span<const std::byte> entry) const {
	constexpr std::size_t kRecords = 0x14, kRecord = 0x1A0, kName = 32, kPlace = 16;
	const auto bad = [](const std::string &what) { return Error{ErrorCode::Corrupt, "named characters: " + what}; };
	if (entry.size() < kRecords) {
		return std::unexpected(bad("shorter than their header"));
	}
	const std::size_t begin = le32(entry, 0), end = le32(entry, 4);
	if (begin != kRecords || end < begin || end > entry.size() || (end - begin) % kRecord != 0) {
		return std::unexpected(bad("records"));
	}
	std::vector<Mission::Named> out;
	for (std::size_t at = begin; at < end; at += kRecord) {
		const std::string name = textAt(entry, at, kName);
		Mission::Named one{nameHash(name), le32(entry, at + 0x40), textAt(entry, at + 0x50, kPlace), {}, le32(entry, at + 0x6C), le32(entry, at + 0x154), name.empty() ? 0 : nameHash(name + "_start"),
							 name.empty() ? 0 : nameHash(name + "_valve_alive")};
		for (std::size_t axis = 0; axis < 3; ++axis) {
			one.position[axis] = std::bit_cast<float>(le32(entry, at + 0x60 + 4 * axis));
			if (!(std::abs(one.position[axis]) < 1e6f)) {
				return std::unexpected(bad("place of one"));
			}
		}
		out.push_back(std::move(one));
	}
	return out;
}

std::expected<Mission, Error> MissionMsnd::read(std::span<const std::byte> entry) const { return parseMission(entry); }

std::expected<Mission, Error> MissionObjectives::read(std::span<const std::byte> entry) const {
	const auto tree = readZrdr(entry);
	if (!tree) {
		return std::unexpected(corrupt(tree.error()));
	}
	const std::vector<ZrdrNode> &top = tree->top.children;
	const std::string *key = top.size() == 2 ? textOf(*tree, top[0]) : nullptr;
	if (key == nullptr || *key != "OBJECTIVES" || top[1].kind() != ZrdrNode::Kind::List) {
		return std::unexpected(corrupt("not OBJECTIVES and a list of them"));
	}
	Mission out;
	for (const ZrdrNode &one : top[1].children) {
		auto objective = objectiveOf(*tree, one);
		if (!objective) {
			return std::unexpected(objective.error());
		}
		out.objectives.push_back(*objective);
	}
	return out;
}

}  // namespace socom::formats
