#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "formats/mission_reader.h"
#include "formats/names.h"

using namespace socom::formats;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

// A tree to write as a ZRDR entry (docs/re/gameplay-zrdr.md): a text, or a list.
struct Tree {
	std::string text;
	std::vector<Tree> list;
	bool isList = false;
};

Tree text(std::string value) { return {std::move(value), {}, false}; }
Tree list(std::vector<Tree> children) { return {{}, std::move(children), true}; }

class Writer {
public:
	Bytes write(const Tree &top) {
		gather(top);
		bytes_.resize(0x40 + 4 * strings_.size());
		// The strings begin where the table of their places ends, said twice.
		put(0x10, static_cast<std::uint32_t>(bytes_.size()));
		put(0x14, static_cast<std::uint32_t>(bytes_.size()));
		for (std::size_t i = 0; i < strings_.size(); ++i) {
			put(0x40 + 4 * i, static_cast<std::uint32_t>(bytes_.size()));
			places_.push_back(static_cast<std::uint32_t>(bytes_.size()));
			for (const char c : strings_[i]) {
				bytes_.push_back(static_cast<std::byte>(c));
			}
			bytes_.push_back(std::byte{0});
		}
		bytes_.resize((bytes_.size() + 15) / 16 * 16);
		node(0, top);
		return bytes_;
	}

private:
	void gather(const Tree &tree) {
		if (!tree.isList) {
			if (std::ranges::find(strings_, tree.text) == strings_.end()) {
				strings_.push_back(tree.text);
			}
			return;
		}
		for (const Tree &child : tree.list) {
			gather(child);
		}
	}
	void put(std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes_[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	}
	void half(std::size_t at, std::uint16_t value) {
		bytes_[at] = static_cast<std::byte>(value);
		bytes_[at + 1] = static_cast<std::byte>(value >> 8);
	}
	void node(std::size_t at, const Tree &tree) {
		if (!tree.isList) {
			half(at, 3);
			const auto found = std::ranges::find(strings_, tree.text) - strings_.begin();
			put(at + 4, places_[static_cast<std::size_t>(found)]);
			return;
		}
		half(at, 4);
		half(at + 2, static_cast<std::uint16_t>(tree.list.size()));
		const std::size_t children = bytes_.size();
		put(at + 4, static_cast<std::uint32_t>(children));
		bytes_.resize(children + 8 * tree.list.size());
		for (std::size_t i = 0; i < tree.list.size(); ++i) {
			node(children + 8 * i, tree.list[i]);
		}
	}

	Bytes bytes_;
	std::vector<std::string> strings_;
	std::vector<std::uint32_t> places_;
};

// Three objectives with made-up names: a primary, a secondary that is a sub-objective, and a bonus one.
Tree objectives() {
	return list({text("OBJECTIVES"),
				 list({list({text("NAME"), list({text("First")}), text("VALVE"), list({text("Goal_A")})}),
					   list({text("NAME"), list({text("Second")}), text("VALVE"), list({text("goal_b")}), text("ISSECONDARY"), list({}), text("ISSUB_OBJECTIVE"), list({})}),
					   list({text("VALVE"), list({text("GOAL_C")}), text("ISBONUS"), list({})})})});
}

void testRead() {
	const MissionObjectives reader;
	check(reader.entry().type == "ZRDR" && reader.entry().name == "objective_list.rdr", "the entry it takes");
	const auto read = reader.read(Writer().write(objectives()));
	if (!read) {
		check(false, "reads: " + read.error().message);
		return;
	}
	check(read->objectives.size() == 3 && read->tasks.empty() && read->groups.empty(), "three objectives and nothing else");
	if (read->objectives.size() != 3) {
		return;
	}
	const auto &a = read->objectives[0], &b = read->objectives[1], &c = read->objectives[2];
	// Hashed as written, not lower-cased.
	check(a.variable == nameHash("Goal_A") && a.variable != nameHash("goal_a"), "a variable's name as written");
	check(a.primary && !a.bonus && a.sets.empty(), "a primary one, with no tasks");
	check(b.variable == nameHash("goal_b") && !b.primary && !b.bonus, "a secondary one");
	check(c.variable == nameHash("GOAL_C") && !c.primary && c.bonus, "a bonus one");
	const auto none = reader.read(Writer().write(list({text("OBJECTIVES"), list({})})));
	check(none && none->objectives.empty(), "none at all");
}

// FTB2's is parseMission as it is: the same answer, here for bytes that are not an MSNd.
void testMsnd() {
	const MissionMsnd reader;
	check(reader.entry().type == "MSNd" && reader.entry().name.empty(), "FTB2's entry");
	const Bytes bytes(0x40);
	const auto read = reader.read(bytes);
	const auto parsed = parseMission(bytes);
	check(!read && !parsed && read.error().message == parsed.error().message, "FTB2's is parseMission");
}

// FTB1's MSNv: records of 1A0 bytes after a head of 14, the player and the teammate first.
Bytes makeNamed() {
	constexpr std::size_t kRecord = 0x1A0;
	Bytes out(0x14 + 2 * kRecord);
	const auto put = [&](std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	const auto write = [&](std::size_t at, const std::string &text) {
		for (std::size_t i = 0; i < text.size(); ++i) {
			out[at + i] = static_cast<std::byte>(text[i]);
		}
	};
	put(0, 0x14);
	put(4, static_cast<std::uint32_t>(out.size()));
	const std::array<std::string, 2> names{"lead", "second"}, places{"s_one", "s_two"};
	for (std::size_t i = 0; i < 2; ++i) {
		const std::size_t at = 0x14 + kRecord * i;
		write(at, names[i]);
		write(at + 0x20, "CALL SIGN");  // the callsign, which is not read
		put(at + 0x40, 0x100 + static_cast<std::uint32_t>(i));
		write(at + 0x50, places[i]);
		put(at + 0x60, std::bit_cast<std::uint32_t>(10.0f * static_cast<float>(i + 1)));
		put(at + 0x6C, 2);
		put(at + 0x154, 0x80000006);
	}
	return out;
}

void testNamed() {
	const NamedMsnv1a0 reader;
	check(reader.team().player == 0 && reader.team().mate == 1 && reader.team().count == 2 && reader.team().choices == 0, "FTB1's team is the first two, with no choice");
	check(NamedMsnv1bc().team().mate == Mission::kMate && NamedMsnv1bc().team().count == Mission::kTeams && NamedMsnv1bc().team().choices == Mission::kChoices, "FTB2's as it was, three to choose from");
	const auto read = reader.read(makeNamed());
	if (!read || read->size() != 2) {
		check(false, "named: " + (read ? std::string("not two") : read.error().message));
		return;
	}
	const auto &a = (*read)[0], &b = (*read)[1];
	check(a.name == nameHash("lead") && a.type == 0x100 && a.place == "s_one" && a.position[0] == 10 && a.way == 2 && a.side == 0x80000006, "the first");
	check(b.name == nameHash("second") && b.type == 0x101 && b.place == "s_two" && b.position[0] == 20, "the second");
	check(a.script == nameHash("lead_start") && b.script == nameHash("second_start"), "each one's own script, NAME_start");
	check(a.alive == nameHash("lead_valve_alive") && b.alive == nameHash("second_valve_alive"), "and whether they live, NAME_valve_alive");
	const auto bad = [&](const std::string &what, const std::function<void(Bytes &)> &damage) {
		Bytes bytes = makeNamed();
		damage(bytes);
		const auto result = reader.read(bytes);
		check(!result && result.error().code == ErrorCode::Corrupt, "named, " + what);
	};
	bad("shorter than the head", [](Bytes &bytes) { bytes.resize(0x10); });
	bad("a part of a record", [](Bytes &bytes) { bytes.resize(bytes.size() - 1); });
	bad("records elsewhere", [](Bytes &bytes) { bytes[0] = std::byte{0x18}; });
	bad("an end past the entry", [](Bytes &bytes) { bytes[5] = std::byte{0x40}; });
	bad("no number for a place", [](Bytes &bytes) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes[0x14 + 0x60 + i] = std::byte{0xFF};
		}
	});
	const auto none = reader.read([] {
		Bytes empty(0x14);
		empty[0] = empty[4] = std::byte{0x14};
		return empty;
	}());
	check(none && none->empty(), "named, none");
}

void testHostile() {
	const MissionObjectives reader;
	const auto reject = [&](const std::string &what, const Bytes &bytes) {
		const auto result = reader.read(bytes);
		check(!result && result.error().code == ErrorCode::Corrupt && result.error().message.starts_with("objective list"), what);
	};
	const Bytes good = Writer().write(objectives());
	for (const std::size_t size : {std::size_t{0}, std::size_t{3}, std::size_t{0x3F}, std::size_t{0x50}, good.size() - 1}) {
		reject("cut at " + std::to_string(size), Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)));
	}
	Bytes far = good;
	far[0x10] = std::byte{0xFF};
	reject("strings outside", far);
	reject("another tree", Writer().write(list({text("ACTIONS"), list({})})));
	reject("no VALVE", Writer().write(list({text("OBJECTIVES"), list({list({text("NAME"), list({text("First")})})})})));
	reject("two names in VALVE", Writer().write(list({text("OBJECTIVES"), list({list({text("VALVE"), list({text("a"), text("b")})})})})));
	reject("two VALVEs", Writer().write(list({text("OBJECTIVES"), list({list({text("VALVE"), list({text("a")}), text("VALVE"), list({text("b")})})})})));
	reject("a key without values", Writer().write(list({text("OBJECTIVES"), list({list({text("VALVE"), list({text("a")}), text("ISBONUS")})})})));
	reject("a key that is a list", Writer().write(list({text("OBJECTIVES"), list({list({list({}), list({})})})})));
	reject("an objective that is a text", Writer().write(list({text("OBJECTIVES"), list({text("VALVE")})})));
}

}  // namespace

int main() {
	testRead();
	testMsnd();
	testNamed();
	testHostile();
	if (failures != 0) {
		std::fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	std::puts("mission_reader_test: all passed");
	return 0;
}
