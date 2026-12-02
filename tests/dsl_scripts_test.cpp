#include <algorithm>
#include <cstdio>
#include <string>

#include "dsl/scripts.h"
#include "dsl/variables.h"
#include "formats/names.h"

using namespace socom;
using dsl::Command;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put(std::vector<std::byte> &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

std::uint32_t get(const std::vector<std::byte> &bytes, std::size_t at) {
	return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
		   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

// A made-up entry: two scripts, one with IF, ELSEIF, ELSE, a WHILE for ever, one with conditions, and a WAIT_UNTIL.
dsl::Zanm madeUp() {
	dsl::Zanm out;
	out.header.resize(0x60);
	put(out.header, 0, 0x10);
	put(out.header, 4, 0x14);
	put(out.header, 8, 0x14);
	put(out.header, 0x10, 0x14);
	put(out.header, 0x18, 0xABCDEF01);
	out.symbols = {0, 0x11111111, 0x22222222, 0x33333333, 0x44444444};
	out.middle = {std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
	out.middlePlaces = {4, 4};
	const auto words = [](std::initializer_list<std::uint32_t> list) { return std::vector<std::uint32_t>(list); };
	const auto condition = [&](std::uint16_t number, std::uint32_t word) { return Command{number, 0, words({word}), std::nullopt}; };
	dsl::Script first;
	first.record.resize(0x70);
	put(first.record, 4, 2);
	first.symbols = {1, 2, 3};
	first.lists.resize(6);  // after three symbols of two bytes
	first.places[0x48] = 6;
	dsl::Block block;
	block.head[1] = 0x102;
	block.commands = {
		{0x11, 1, words({0x10, 0x3F800000}), std::nullopt},
		{0x04, 2, words({0}), std::vector<Command>{condition(0x30, 5)}},
		{0x14, 0, words({0x00010001}), std::nullopt},
		{0x04, 2, words({0}), std::vector<Command>{condition(0x0C, 0x3F000000)}},
		{0x33, 0, words({0xFEEE8227}), std::nullopt},
		{0x07, 2, words({0}), std::nullopt},
		{0x05, 2, words({0}), std::vector<Command>{condition(0x30, 6)}},
		{0x06, 2, words({0}), std::nullopt},
		{0x2C, 2, words({1}), std::nullopt},
		{0x11, 1, words({0x10, 0x40000000}), std::nullopt},
		{0x2D, 2, words({0}), std::nullopt},
		{0x07, 2, words({0}), std::nullopt},
	};
	first.blocks.push_back(block);
	dsl::Block second;
	second.head[0] = 2;
	second.head[1] = 0x104;
	second.commands = {
		{0x2C, 2, words({0}), std::vector<Command>{condition(0x30, 7)}},
		{0x12, 0, words({0x0A01, 0}), std::vector<Command>{condition(0x30, 8), condition(0x0C, 0x3E800000)}},
		{0x2D, 2, words({0}), std::nullopt},
		{0x99, 3, {}, std::nullopt},
	};
	first.blocks.push_back(second);
	dsl::Script other;
	other.record.resize(0x70);
	other.symbols = {4};
	other.coded = false;
	out.scripts = {first, other};
	return out;
}

// The same entry once it went through bytes: with every worked-out word as the writer works it out.
dsl::Zanm settled() {
	const auto bytes = dsl::writeZanm(madeUp());
	return *dsl::readZanm(bytes);
}

void roundTrip() {
	const auto bytes = dsl::writeZanm(madeUp());
	const auto read = dsl::readZanm(bytes);
	check(read.has_value(), "a made-up entry is read: " + (read ? std::string() : read.error().what));
	if (!read) {
		return;
	}
	check(dsl::writeZanm(*read) == bytes, "and written to the same bytes");
	check(read->symbols == madeUp().symbols && read->scripts.size() == 2 && read->scripts[0].blocks.size() == 2 && !read->scripts[1].coded, "its parts");
	check(get(bytes, 12) == bytes.size() - 0x10 && get(bytes, 0x20) == 0x60 && get(bytes, 0x24) == 0x60 + 8 + 4 * 5, "the size and the symbols in the header");
	const auto &commands = read->scripts[0].blocks[0].commands;
	check(commands[1].words[0] == 1 && commands[3].words[0] == 2 && commands[5].words[0] == 2 && commands[6].words[0] == 1 && commands[11].words[0] == 1,
		  "IFs, ELSEIF, ELSE and ENDIF carry their depth");
	// In the block, past its header of 1C: WHILE after 23 words of commands, END_WHILE 5 later. Each has the other's place.
	const std::uint32_t loop = commands[8].words[0], back = commands[10].words[0];
	check((loop & 0xFFFF) == 1 && (loop >> 16) == 0x1C + 4 * 28 && (back >> 16) == 0x1C + 4 * 23, "WHILE and END_WHILE point at each other: " + std::to_string(loop >> 16) + " " + std::to_string(back >> 16));
}

void throughSource() {
	const dsl::Zanm base = settled();
	const auto bytes = dsl::writeZanm(base);
	const dsl::Pin pin{"SP.ZDB", "made.up", "ZANM", std::string(64, '0')};
	const std::string text = dsl::decompile(base, "TEST-00001", "GAME/RUN/X", pin, {{0x22222222, "second_one"}});
	check(text.contains("names {\n\tsecond_one = #22222222\n}") && text.contains("if {") && text.contains("} elseif {") && text.contains("} else {") && text.contains("while then {") &&
			  text.contains("while {") && text.contains("op 0x12 flags 0 [0x00000A01 0x00000000] {") && !text.contains("op 0x04") && !text.contains("op 0x2D"),
		  "IF and WHILE as blocks, other commands as ops, a known name by its name:\n" + text);
	dsl::Messages messages;
	const auto mission = dsl::read("made.mission", text, messages);
	const auto again = dsl::compile(mission, base, messages);
	check(!messages.failed() && again && dsl::writeZanm(*again) == bytes, "read back and compiled on its base, the same bytes");

	// Edited: a word changes, and nothing else.
	std::string edited = text;
	edited.replace(edited.find("0x40000000"), 10, "0x40400000");
	dsl::Messages told;
	const auto other = dsl::compile(dsl::read("made.mission", edited, told), base, told);
	const auto changed = other ? dsl::writeZanm(*other) : std::vector<std::byte>{};
	std::size_t differ = 0;
	for (std::size_t i = 0; i < std::min(changed.size(), bytes.size()); ++i) {
		differ += changed[i] != bytes[i];
	}
	check(changed.size() == bytes.size() && differ == 1, "an edited word is the only change: " + std::to_string(differ));

	for (const auto &[what, from, to] : {std::tuple{"a symbol that is not the entry's", "symbols [#11111111", "symbols [#99999999"},
										 std::tuple{"a sequence not named by its script", "sequence #11111111", "sequence #44444444"},
										 std::tuple{"a script too many", "script @1 {", "script @2 {"}, std::tuple{"an op without flags", "op 0x99 flags 3", "op 0x99 3"},
										 std::tuple{"conditions where an op has none", "op 0x14 flags 0 [0x00010001]", "op 0x14 flags 0 [0x00010001] { op 0x30 flags 0 }"},
										 std::tuple{"a flag of 16", "op 0x99 flags 3", "op 0x99 flags 16"}}) {
		std::string broken = text;
		const auto at = broken.find(from);
		check(at != std::string::npos, std::string("in the source: ") + from);
		if (at == std::string::npos) {
			continue;
		}
		broken.replace(at, std::string_view(from).size(), to);
		dsl::Messages bad;
		const auto compiled = dsl::compile(dsl::read("made.mission", broken, bad), base, bad);
		check(!compiled && bad.failed(), std::string(what) + " is an error");
	}
}

void hostile() {
	const auto bytes = dsl::writeZanm(madeUp());
	std::size_t read = 0;
	for (std::size_t size = 0; size < bytes.size(); ++size) {
		const auto part = dsl::readZanm(std::span(bytes).first(size));
		read += part.has_value();
		if (part) {
			(void)dsl::writeZanm(*part);
		}
	}
	check(read < bytes.size() / 2, "most of the entry cut short is refused, and nothing reads past the end: " + std::to_string(read));
	for (std::size_t at = 0; at < bytes.size(); ++at) {
		for (const std::byte value : {std::byte{0xFF}, std::byte{0x00}, std::byte{0x7F}}) {
			auto broken = bytes;
			broken[at] = value;
			if (const auto part = dsl::readZanm(broken)) {
				(void)dsl::writeZanm(*part);
			}
		}
	}
	check(true, "a corrupt byte anywhere reads without harm");
}

void variables() {
	std::vector<std::byte> entry(5 * 8);
	const std::uint32_t gate = formats::nameHash("gate_open");
	const std::array<std::pair<std::uint32_t, std::uint32_t>, 5> records{{{gate, 0x09000000}, {0x12345678, 0x0B000003}, {gate, 0x09000001}, {0xCAFEF00D, 0x8BFFFFFF}, {0x01020304, 0x09000000}}};
	for (std::size_t i = 0; i < records.size(); ++i) {
		put(entry, 8 * i, records[i].first);
		put(entry, 8 * i + 4, records[i].second);
	}
	const dsl::Pin pin{"SP.ZDB", "made.up", "VALV", std::string(64, '0')};
	const std::string text = dsl::decompileVariables(entry, "TEST-00001", "GAME/RUN/X", pin, {{gate, "gate_open"}, {0x01020304, "label_one"}});
	check(text.contains("names {\n\tgate_open, label_one = #01020304\n}") && text.contains("variable gate_open = 0\n") && text.contains("variable #12345678 = 3 tag 0x0B\n") &&
			  text.contains("variable gate_open again = 1\n") && text.contains("variable #CAFEF00D = 16777215 tag 0x8B\n"),
		  "values, tags that are not 9, a variable that comes again, names and hashes:\n" + text);
	dsl::Messages messages;
	const auto again = dsl::compileVariables(dsl::read("v.mission", text, messages), messages);
	check(!messages.failed() && again && *again == entry, "read back to the same bytes");
	for (const auto &[what, from, to] : {std::tuple{"again of one that did not come before", "variable #12345678 = 3", "variable #12345678 again = 3"},
										 std::tuple{"one that came before without again", "variable gate_open again = 1", "variable gate_open = 1"},
										 std::tuple{"a value of more than 24 bits", "= 16777215", "= 16777216"}, std::tuple{"a tag of more than a byte", "tag 0x0B", "tag 0x100"},
										 std::tuple{"something else", "variable #12345678 = 3 tag 0x0B", "set #12345678 = 3"}}) {
		std::string broken = text;
		broken.replace(broken.find(from), std::string_view(from).size(), to);
		dsl::Messages bad;
		check(!dsl::compileVariables(dsl::read("v.mission", broken, bad), bad) && bad.failed(), std::string(what) + " is an error");
	}
}

}  // namespace

int main() {
	variables();
	roundTrip();
	throughSource();
	hostile();
	return failures == 0 ? 0 : 1;
}
