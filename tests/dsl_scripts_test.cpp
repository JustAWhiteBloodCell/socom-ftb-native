#include <algorithm>
#include <bit>
#include <cstdio>
#include <string>

#include "dsl/actions.h"
#include "dsl/aimm.h"
#include "dsl/characters.h"
#include "dsl/universe.h"
#include "dsl/msnd.h"
#include "dsl/scripts.h"
#include "dsl/variables.h"
#include "dsl/zrdr.h"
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
	// The part after the symbols: a list of one track, at 10 of the part, whose keys are at 40 (places from the part's start).
	out.middle.assign(0x50, std::byte{0});
	put(out.middle, 0, 0x10);
	put(out.middle, 0x10 + 0x24, 0x40);
	put(out.middle, 0x40, 0xABCD);
	out.middlePlaces = {4, 4};
	const auto words = [](std::initializer_list<std::uint32_t> list) { return std::vector<std::uint32_t>(list); };
	const auto condition = [&](std::uint16_t number, std::uint32_t word) { return Command{number, 0, words({word}), std::nullopt}; };
	dsl::Script first;
	first.record.resize(0x70);
	put(first.record, 4, 2);
	first.symbols = {1, 2, 3};
	first.lists.resize(10);  // after three symbols of two bytes and two of zeros, so that the list is at a multiple of 4
	first.places[0x48] = 8;
	first.record[0x3B] = std::byte{1};  // one item of 8 bytes in it, as the disc's lists are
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
	const std::uint32_t part = get(bytes, 0x24);
	check(get(bytes, part) == part + 0x10 && get(bytes, part + 0x10 + 0x24) == part + 0x40 && read->middle == madeUp().middle,
		  "a track and its keys are places in the entry, and read back from the part's start");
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

	// A new script like the first, with one symbol more, its name: its lists move with its symbols.
	std::string grown = text;
	grown.insert(grown.find("]", grown.find("\nsymbols [")), " fresh");
	grown += "\nscript fresh like @0 {\n\tsymbols [#11111111 #22222222 #33333333 fresh]\n\tsequence fresh mode 0x102 {\n\t\top 0x99 flags 3\n\t}\n}\n";
	dsl::Messages growing;
	const auto more = dsl::compile(dsl::read("made.mission", grown, growing), base, growing);
	const auto moreBack = more ? dsl::readZanm(dsl::writeZanm(*more)) : std::unexpected(dsl::ZanmError{"not compiled"});
	// Four symbols end where three and their two bytes of zeros did: the list stays at 8, and the code at a multiple of 16.
	const auto codeAt = [](const dsl::Script &script) {
		return static_cast<std::uint32_t>(script.record[0x60]) | static_cast<std::uint32_t>(script.record[0x61]) << 8 | static_cast<std::uint32_t>(script.record[0x62]) << 16 |
			   static_cast<std::uint32_t>(script.record[0x63]) << 24;
	};
	check(moreBack && moreBack->scripts.size() == 3 && moreBack->scripts[2].symbols.size() == 4 &&
			  std::equal(base.scripts[0].lists.begin() + 2, base.scripts[0].lists.end(), moreBack->scripts[2].lists.begin()) && codeAt(moreBack->scripts[2]) % 4 == 0 &&
			  std::to_integer<int>(moreBack->scripts[2].record[0]) == 3 && moreBack->scripts[2].places.at(0x48) == base.scripts[0].places.at(0x48) &&
			  moreBack->scripts[0].blocks == base.scripts[0].blocks && std::equal(base.scripts[0].lists.begin(), base.scripts[0].lists.begin() + 10, moreBack->scripts[0].lists.begin()) &&
			  moreBack->scripts[0].places == base.scripts[0].places && codeAt(moreBack->scripts[0]) % 4 == 0 &&
			  moreBack->scripts[2].blocks.size() == 1,
		  "a new script like another, named by its own symbol: " + (growing.all().empty() ? std::string() : growing.all().front().text));
	// A call that the base did not make gets a link, so that the game knows it: one more in the caller's table, after its lists.
	std::string calling = grown;
	calling.insert(calling.find("\t\top 0x99 flags 3"), "\t\tcall fresh\n");
	const auto own = calling.find("\tsymbols [#11111111 second_one #33333333]");
	calling.insert(own + std::string_view("\tsymbols [#11111111 second_one #33333333").size(), " fresh");
	dsl::Messages linking;
	const auto linked = dsl::compile(dsl::read("made.mission", calling, linking), base, linking);
	const auto linkedBack = linked ? dsl::readZanm(dsl::writeZanm(*linked)) : std::unexpected(dsl::ZanmError{"not compiled"});
	if (linkedBack) {
		const auto &script = linkedBack->scripts[0];
		const std::size_t links = std::to_integer<std::size_t>(script.record[0x3F]), at = script.places.at(0x58) - 2 * script.symbols.size();
		// The links are the last list; after them only the zeros that bring the code to a multiple of 16.
		check(links == 1 && at + 12 <= script.lists.size() && std::all_of(script.lists.begin() + static_cast<std::ptrdiff_t>(at + 12), script.lists.end(), [](std::byte b) { return b == std::byte{0}; }) && std::to_integer<int>(script.lists[at]) == 3 && std::to_integer<int>(script.lists[at + 1]) == 0,
			  "a call to a new script gets a link in its caller: " + std::to_string(links));
	} else {
		check(false, "a call to a new script compiles: " + (linking.all().empty() ? std::string() : linking.all().front().text));
	}
	for (const auto &[what, like] : {std::pair{"a new script like one that is not", "\nscript other like @5 {\n\tsymbols [#11111111]\n}\n"},
									 std::pair{"a new script whose name is none of its symbols", "\nscript other like @0 {\n\tsymbols [#11111111]\n}\n"}}) {
		dsl::Messages wrong;
		check(!dsl::compile(dsl::read("made.mission", text + like, wrong), base, wrong), std::string(what) + " is an error");
	}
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

// Objects placed and turned: the player once, by its name; two objects of one symbol, which stay op lines.
void places() {
	dsl::Zanm made = madeUp();
	made.symbols.push_back(formats::nameHash("player"));
	dsl::Script &script = made.scripts[0];
	script.symbols = {1, 2, 5};
	// Three objects of 8 bytes after two bytes of zeros, and no other list.
	script.lists.assign(26, std::byte{0});
	script.places.clear();
	script.places[0x44] = 8;
	script.record[0x3A] = std::byte{3};
	script.record[0x3B] = std::byte{0};
	script.lists[3] = std::byte{2};  // object 0: player; objects 1 and 2: the first symbol
	const auto f = [](float value) { return std::bit_cast<std::uint32_t>(value); };
	script.blocks[1].commands = {
		{0x15, 2, {0x00000001, f(1.5F), f(-2.0F), f(0.25F)}, std::nullopt},
		{0x16, 2, {0x00000002, 0, f(-2.3561945F), 0}, std::nullopt},
		{0x15, 2, {0x00010001, f(1.0F), f(2.0F), f(3.0F)}, std::nullopt},
		{0x15, 2, {0x02F90001, 0, 0, 0}, std::nullopt},
	};
	const auto bytes = dsl::writeZanm(made);
	const auto base = dsl::readZanm(bytes);
	check(base.has_value(), "an entry with objects is read");
	if (!base) {
		return;
	}
	const dsl::Pin pin{"SP.ZDB", "made.up", "ZANM", std::string(64, '0')};
	const std::string text = dsl::decompile(*base, "TEST-00001", "GAME/RUN/X", pin, {});
	check(text.contains("place player at (1.5, -2, 0.25)\n") && text.contains("turn player to (0, -2.3561945, 0) form 2\n") && text.contains("place object 0x0001 at (1, 2, 3)\n") &&
			  text.contains("place object 0x02F9 at (0, 0, 0)\n"),
		  "the player placed and turned by name, the rest by their objects' numbers:\n" + text);
	dsl::Messages messages;
	const auto again = dsl::compile(dsl::read("p.mission", text, messages), *base, messages);
	check(!messages.failed() && again && dsl::writeZanm(*again) == bytes, "placed and turned, through source to the same bytes");
	std::string moved = text;
	moved.replace(moved.find("(1.5,"), 5, "(21.5,");
	dsl::Messages told;
	const auto other = dsl::compile(dsl::read("p.mission", moved, told), *base, told);
	const auto changed = other ? dsl::readZanm(dsl::writeZanm(*other)) : std::unexpected(dsl::ZanmError{});
	check(changed && changed->scripts[0].blocks[1].commands[0].words[1] == f(21.5F) && changed->scripts[0].blocks[1].commands[1] == base->scripts[0].blocks[1].commands[1],
		  "a place moved in source moves the player alone");
	for (const auto &[what, from, to] : {std::tuple{"an object that is not the script's", "place player at", "place #22222222 at"},
										 std::tuple{"two numbers for three", "(1.5, -2, 0.25)", "(1.5, -2)"},
										 std::tuple{"at for to", "turn player to", "turn player at"}}) {
		std::string broken = text;
		broken.replace(broken.find(from), std::string_view(from).size(), to);
		dsl::Messages bad;
		check(!dsl::compile(dsl::read("p.mission", broken, bad), *base, bad), std::string(what) + " is an error");
	}
}

// A PARTICLE_SOURCE of 56 fixed words, two colors and two sizes after them, with their places in 51 and 52.
Command particles() {
	Command out{0x1E, 2, std::vector<std::uint32_t>(56, 7), std::nullopt};
	out.words[51] = (4 * 57) << 16 | 0x11;
	out.words[52] = 0x22220000 | (4 * 67);
	for (const float value : {0.0F, 1.0F, 0.5F, 0.25F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 2.0F, 1.0F, 3.0F}) {
		out.words.push_back(std::bit_cast<std::uint32_t>(value));
	}
	return out;
}

// A LIGHT with two keys of reach and one of color after its 16 words, their counts and places in 12 and 15.
Command lightWithKeys() {
	Command out{0x23, 2, std::vector<std::uint32_t>(16, 0), std::nullopt};
	out.words[0] = 0x000154D2;
	out.words[12] = (4 * 17) << 16 | 2;
	out.words[15] = (4 * 23) << 16 | 1;
	for (int i = 0; i < 14; ++i) {
		out.words.push_back(std::bit_cast<std::uint32_t>(0.5F * static_cast<float>(i)));
	}
	return out;
}

// OBJECT_MOTION_SI_SCRIPT with two parts: tracks 3 and 4, of objects 1 and 0.
Command particlesTracks() {
	Command out{0x1D, 0, {2}, std::nullopt};
	for (const std::uint32_t second : {3u << 16 | 1u << 8, 4u << 16}) {
		std::vector<std::uint32_t> part(15, 0);
		part[0] = 0xF00000;
		part[1] = second;
		out.words.insert(out.words.end(), part.begin(), part.end());
	}
	return out;
}

// Commands by their words: variables set and compared, waits, chances, joins, what is shown, calls and stops.
void scriptWords() {
	dsl::Zanm made = madeUp();
	made.symbols.push_back(formats::nameHash("this"));
	dsl::Script &script = made.scripts[0];
	script.symbols = {1, 2, 3, 5};
	const auto f = [](float value) { return std::bit_cast<std::uint32_t>(value); };
	const auto valve = [](std::uint32_t variable, std::uint32_t value, std::uint32_t kind) { return Command{0x63, 2, {variable, value, kind}, std::nullopt}; };
	script.blocks[1].commands = {
		valve(0, 5, 0x20B),
		valve(1, 1, 0x30C),
		valve(0, 2, 0x1A0F),
		{0x04, 2, {0}, std::vector<Command>{valve(0, 3, 0x202), {0x30, 2, {3}, std::nullopt}, {0x30, 2, {1}, std::nullopt}, valve(1, 2, 0x1A01), {0x0C, 2, {f(0.25F)}, std::nullopt}}},
		{0x11, 0, {0x09, f(1.5F)}, std::nullopt},
		{0x07, 2, {0}, std::nullopt},
		{0x11, 0, {0x10, 10}, std::nullopt},
		{0x11, 0, {0x0A, f(2.0F)}, std::nullopt},
		{0x11, 0, {0x29, 7, f(2.0F), f(3.0F)}, std::nullopt},
		{0x14, 2, {0x00F90001}, std::nullopt},
		{0x37, 2, {1}, std::nullopt},
		{0x38, 2, {1}, std::nullopt},
		{0x33, 2, {3}, std::nullopt},
		{0x32, 2, {0x02000204, 0x100, 0, 0}, std::nullopt},
		{0x32, 2, {0x01000000, 0, 0, 0}, std::nullopt},
		{0x12, 2, {0x0A00, 0}, std::vector<Command>{valve(2, 4, 0x206)}},
		{0x8E, 0, {0, 0x000B0002, f(0.5F), 0x00010001, 0xFFFFFFFF}, std::nullopt},
		{0x04, 2, {0}, std::vector<Command>{{0x8E, 0, {0, 0x00020007, 4, 0xFFFF0000, 0xFFFFFFFF}, std::nullopt}, {0x92, 0, {0, 0, 0, 0x1234, 0, 0x00020001, 0xFFFFFFFF, 0x100}, std::nullopt},
											{0x87, 0, {0, 0x16, 0x00000001, 0xFFFFFFFF}, std::nullopt}, {0x88, 0, {0, 0, 0, 0xFFFF0000, 0xFFFFFFFF, 0x00020001, 0xFFFFFFFF}, std::nullopt},
											{0x03, 2, {}, std::nullopt}}},
		{0x07, 2, {0}, std::nullopt},
		{0x97, 0, {0, 2, 0x00010001, 0xFFFFFFFF, 0, 0, 0, 0}, std::nullopt},
		{0x97, 0, {0, 3, 0xFFFF0000, 0xFFFFFFFF}, std::nullopt},
		{0x21, 2, {0x82, 1, 0, 0, 0xFA, 0, 0, 0}, std::nullopt},
		{0x21, 2, {0x10C, 2, 0, 0, 0, f(1.0F), f(-2.0F), f(0.5F)}, std::nullopt},
		{0x21, 2, {0x880, 0, 0, 0, 0, 0, 0, 0}, std::nullopt},
		particles(),
		{0x98, 0, {0, 0x00060625, 0, 0x00010001, 0xFFFFFFFF, 0x00010000, 0x00000002}, std::nullopt},
		{0x7E, 0, {0, 0xFFFFFFFF, 0x6574614D, 0x00000072, 0}, std::nullopt},
		{0x3C, 2, {1, 0, 0, 0, f(5.0F), 0, 0, 0, 0, 0, 0x5F59454B, 0x00004E4F}, std::nullopt},
		{0x90, 1, {0, 0, 0, f(0.65F), 0, 0, 0, 0x04040401, 0x00010001, 0xFFFFFFFF, 0, 0x33333333}, std::nullopt},
		{0x84, 0, {0, 0xFFFF0000, 0xFFFFFFFF, f(3.5F), 0x18009, 3 << 13 | 4, 5 << 13 | 6}, std::nullopt},
		{0x84, 0, {0, 0x00020001, 0xFFFFFFFF, f(2.0F), 0x20001, 0xABCD}, std::nullopt},
		{0x01, 0, {0, 0}, std::nullopt},
		{0x2C, 2, {1}, std::nullopt},
		{0x10, 2, {1, 0xFFFFFFFF}, std::nullopt},
		{0x31, 2, {}, std::nullopt},
		{0x2D, 2, {0}, std::nullopt},
		{0x04, 2, {0}, std::vector<Command>{{0x30, 2, {4}, std::nullopt}, {0x03, 2, {}, std::nullopt}, {0x30, 2, {5}, std::nullopt}}},
		{0x07, 2, {0}, std::nullopt},
		{0xA9, 2, {0x6B72614D, 0x31, 0, 0, 0, 0, 0, 0, 1}, std::nullopt},
		{0x15, 2, {0x02F90040, f(1.0F), f(2.0F), f(3.0F)}, std::nullopt},
		{0x44, 2, {1, 7, 8}, std::nullopt},
		{0x3E, 2, {1, 2, f(10.0F), f(10.0F)}, std::nullopt},
		{0x9A, 0, {0, 0x30000, 0x00020001, 0xFFFFFFFF, 0, 0, 0}, std::nullopt},
		{0x9A, 0, {0, 0x8, 0, 0, 0, 5}, std::nullopt},
		{0x19, 1, {0x00FA0061, 0, 0, 0, 0, 0, f(1.0F), 0, f(-0.5F), 0, f(0.5F), 0, f(0.2F), 0, 0}, std::nullopt},
		particlesTracks(),
		{0x24, 2, std::vector<std::uint32_t>(7, 0), std::nullopt},
		{0x40, 0, {0x00010103, 0x0201, f(-1.0F), 9, f(1.0F), f(2.0F), f(3.0F), f(-0.0F), 0, f(-1.0F)}, std::nullopt},
		lightWithKeys(),
		{0x8C, 0, {0, f(13.0F), 0, 0, 0, 0, f(-1.0F), f(18.0F), 0xFA, 0x41}, std::nullopt},
		{0x96, 0, {0, 2, 0xFFFF0000, 0xFFFFFFFF}, std::nullopt},
		{0x1C, 0, {0xF9, f(0), f(1), f(999.99F), f(0.001F)}, std::nullopt},
		{0x1C, 0, {2, f(1), f(0), f(-1.0F / 3), f(3)}, std::nullopt},
		{0x96, 0, {0, 0x10004, 0x00020001, 0xFFFFFFFF}, std::nullopt},
		{0x80, 0, {2, 0, 0, f(-13.0F), f(50.0F), f(0.25F), 0xFA, 0xE0001}, std::nullopt},
	};
	const auto bytes = dsl::writeZanm(made);
	const auto base = dsl::readZanm(bytes);
	check(base.has_value(), "an entry with commands of words is read");
	if (!base) {
		return;
	}
	const dsl::Pin pin{"SP.ZDB", "made.up", "ZANM", std::string(64, '0')};
	const std::map<std::uint32_t, std::string> known{{0x11111111, "alpha"}, {0x22222222, "beta"}, {0x33333333, "gamma"}};
	const std::string text = dsl::decompile(*base, "TEST-00001", "GAME/RUN/X", pin, known);
	for (const std::string_view line : {"\t\tset alpha = 5\n", "\t\tset own beta += 1\n", "\t\tset alpha |= gamma\n", "\t\t\talpha == 3\n\t\t\tor\n\t\t\tnot\n\t\t\tbeta != gamma\n\t\t\tchance 0.25\n",
										"\t\twait 1.5s\n", "\t\twait 10f\n", "\t\twait 2s form 10\n", "\t\twait 2s plus up to 3s copy 0x00000007\n", "\t\tshow this\n",
										"\t\tcall sequence beta\n", "\t\tstop sequence beta\n", "\t\tstop this\n", "\t\tcall gamma and wait bits 0x000004 with [0x00000100 0x00000000 0x00000000]\n",
										"\t\tcall beta\n", "\t\twait until every 10f {\n\t\t\tgamma <= 4\n", "\t\tset param 2 of beta = 0.5\n",
										"\t\t\tparam 7 of self == 4\n\t\t\tgamma in region 0x00001234\n\t\t\talpha in state 0x16\n\t\t\tself sees gamma\n\t\t\tfalse\n",
										"\t\thold beta\n", "\t\trelease self words 4\n", "\t\tsound beta at this\n",
										"\t\tstop sound gamma at (1, -2, 0.5) at effect\n", "\t\tsound alpha bits 0x00000800\n", "\t\tparticles {\n",
										"\t\t\tcolors [(0, 1, 0.5, 0.25, 1), (1, 1, 1, 1, 0)]\n\t\t\tsizes [(0, 2), (1, 3)]\n\t\t}\n", " 0x00000011 0x22220000", "\t\tsay [alpha beta gamma] by beta and wait anyhow\n", "\t\tnote \"Mater\" room 1\n", "\t\tmessage \"KEY_ON\" at bottom for 5s\n", "\t\tanimate beta with [gamma] for 0.65s\n",
										"\t\tgo self to [(3, 4) (5, 6)] speed 3.5 near put\n", "\t\tgo gamma along 0x0000ABCD speed 2\n", "\t\talign 2\n", "\t\t\tloop forever\n\t\t\tbreak\n",
										"\t\t\tbegin\n\t\t\tfalse\n\t\t\tend\n", "\t\thide mark \"Mark1\" room 6\n", "\t\tplace object 0x02F9 at (1, 2, 3) form 64\n", "\t\task beta with [0x00000007 0x00000008]\n",
										"\t\ttimer 2 for 10s with [0x00000001]\n", "\t\tset state 0x00030000 of gamma zeros 3\n", "\t\tset state 0x00000008 of nobody with [0x00000000 0x00000005]\n",
										"\t\trotate this from (0, 0, 0, 1) to (0, -0.5, 0, 0.5) in 0.2s relative\n", "\t\tfollow tracks [(3, object 1), (4, object 0)]\n", "\t\tblur\n",
										"\t\tfire beta from object 1 at object 2 toward (-0, 0, -1) value -1 plus (1, 2, 3) around self bits 0x00000100 with [0x00000009]\n",
										"\t\tlight {\n", "\t\t\treach [(0, 0.5, 1), (1.5, 2, 2.5)]\n\t\t\tcolors [(3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5)]\n",
										"\t\tmove character 0 to (13, 0, 0) of this short 18 level with [0x00000000 0x00000000 0xBF800000]\n", "\t\tset stance gamma of character 0\n",
										"\t\tset animation 65540 of gamma\n", "\t\tfade this from 0 to 1 for 0.001s by 999.99\n", "\t\tfade object 2 from 1 to 0 for 3s by -0.33333334\n", "\t\tevent 1 at (0, 0, -13) of this reach 50 for 0.25s by character 2\n"}) {
		check(text.contains(line), "a command by its words: " + std::string(line) + "\n" + text);
	}
	dsl::Messages messages;
	const auto again = dsl::compile(dsl::read("w.mission", text, messages), *base, messages);
	check(!messages.failed() && again && dsl::writeZanm(*again) == bytes, "commands by their words, through source to the same bytes: " + (messages.all().empty() ? std::string() : messages.all().front().text));
	std::string edited = text;
	edited.replace(edited.find("set alpha = 5"), 13, "set alpha = 7");
	edited.replace(edited.find("wait 1.5s"), 9, "wait 2.5s");
	dsl::Messages told;
	const auto other = dsl::compile(dsl::read("w.mission", edited, told), *base, told);
	const auto changed = other ? dsl::readZanm(dsl::writeZanm(*other)) : std::unexpected(dsl::ZanmError{});
	check(changed && changed->scripts[0].blocks[1].commands[0].words[1] == 7 && changed->scripts[0].blocks[1].commands[4].words[1] == f(2.5F), "a value and a wait changed by their words");
	for (const auto &[what, from, to] : {std::tuple{"a variable that is not the script's", "set alpha = 5", "set omega = 5"}, std::tuple{"a wait without its unit", "wait 1.5s", "wait 1.5"},
										 std::tuple{"a change that is none", "set alpha = 5", "set alpha == 5"}, std::tuple{"a call cut short", "call beta\n", "call\n"},
										 std::tuple{"own with a variable", "set alpha |= gamma", "set own alpha |= gamma"}}) {
		std::string broken = text;
		broken.replace(broken.find(from), std::string_view(from).size(), to);
		dsl::Messages bad;
		check(!dsl::compile(dsl::read("w.mission", broken, bad), *base, bad), std::string(what) + " is an error");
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

// A made-up mission: one record of section 0, two objectives, a task, an area with vectors of vectors, a group.
dsl::Msnd madeUpMission() {
	dsl::Msnd out;
	out.head = {0x12345678, 0x9ABCDEF0, 0, 0, 0, 0, 0};
	const auto record = [](std::uint32_t size, std::uint32_t first) {
		dsl::MsndRecord one;
		one.words.assign(size / 4, 0);
		one.words[0] = first;
		return one;
	};
	auto card = record(0x8C, 1);
	card.vectors[0x30] = {{1, 2, 3}, std::nullopt};
	out.sections[0].push_back(card);
	for (std::uint32_t i = 0; i < 2; ++i) {
		auto objective = record(0xA0, 0x10 + i);
		objective.vectors[0x60] = {{}, std::vector<std::vector<std::uint32_t>>{{i}, {}, {7, 8}}};
		objective.vectors[0x84] = {{0xAAAA}, std::nullopt};
		out.sections[1].push_back(objective);
	}
	auto task = record(0xF0, 0x20);
	task.vectors[0xBC] = {{5}, std::nullopt};
	task.vectors[0x54] = {{6, 6}, std::nullopt};
	out.sections[2].push_back(task);
	auto area = record(0x44, 0x30);
	area.vectors[0x10] = {{}, std::vector<std::vector<std::uint32_t>>{{1}, {2, 3}}};
	out.sections[3].push_back(area);
	out.sections[4].push_back(record(0x100, 0x40));
	return out;
}

void missions() {
	const auto bytes = dsl::writeMsnd(madeUpMission());
	const auto read = dsl::readMsnd(bytes);
	check(read.has_value() && dsl::writeMsnd(*read) == bytes, "a made-up mission is read and written to the same bytes");
	check(get(bytes, 0x1C) == 0x90 && get(bytes, 0x1C + 16 * 6) == get(bytes, 0x1C + 16 * 6 + 4) && get(bytes, 0x1C + 16 * 6) == bytes.size(), "sections follow the head, to the end");
	if (!read) {
		return;
	}
	const dsl::Pin pin{"SP.ZDB", "made.up", "MSNd", std::string(64, '0')};
	const std::string text = dsl::decompileMsnd(*read, "TEST-00001", "GAME/RUN/X", pin);
	dsl::Messages messages;
	const auto again = dsl::compileMsnd(dsl::read("m.mission", text, messages), messages);
	check(!messages.failed() && again && dsl::writeMsnd(*again) == bytes, "through source to the same bytes:\n" + text);
	check(text.contains("\t\ttasks (16, 0)\n") && text.contains("\t\ttype script rest 0x00000000\n") && text.contains("\t\tearns (32, 0)\n") && text.contains("\t\tpick 0\n"),
		  "known fields by name");
	check(text.contains("\nobjectives {\n\tobjective {") && text.contains("\ntasks {\n\ttask {") && text.contains("\nareas {\n\tarea {") && text.contains("\ngroups {\n\tgroup {") &&
			  text.contains("\nsection 0 {\n\trecord {") && text.contains("needs [[0],\n\t\t\t[],\n\t\t\t[7 8]]") && text.contains("follows [#0000AAAA]") && text.contains("regions [6 6]") &&
			  text.contains("groups [[1],\n\t\t\t[2 3]]") && text.contains("at 0xBC [0x00000005]"),
		  "known sections, records and vectors by name");
	std::string killing = text;
	killing.replace(killing.find("type script"), 11, "type kill");
	dsl::Messages killed;
	const auto kind = dsl::compileMsnd(dsl::read("m.mission", killing, killed), killed);
	check(kind && (kind->sections[2][0].words[0x78 / 4] & 0x1F) == 1, "a kind of task by its word");
	// A mission grows: a task like the first, to reach region 3, and an objective that needs it.
	std::string grown = text;
	const auto tasksEnd = grown.find("\n}\n", grown.find("\ntasks {"));
	grown.insert(tasksEnd + 1, "\ttask like @0 {\n\t\ttype reach\n\t\tregions [3]\n\t}\n");
	const auto objectivesEnd = grown.find("\n}\n", grown.find("\nobjectives {"));
	grown.insert(objectivesEnd + 1, "\tobjective like @1 {\n\t\tneeds [[1]]\n\t\trank secondary\n\t}\n");
	dsl::Messages growing;
	const auto more = dsl::compileMsnd(dsl::read("m.mission", grown, growing), growing);
	const auto moreBack = more ? dsl::readMsnd(dsl::writeMsnd(*more)) : std::unexpected(std::string());
	check(moreBack && moreBack->sections[2].size() == 2 && moreBack->sections[1].size() == 3, "records added like others: " + (growing.all().empty() ? std::string() : growing.all().front().text));
	if (moreBack && moreBack->sections[2].size() == 2 && moreBack->sections[1].size() == 3) {
		const auto &task = moreBack->sections[2][1];
		auto expected = read->sections[2][0].words;
		expected[0x78 / 4] = 12;
		check(task.words == expected && task.vectors.at(0x54).words == std::vector<std::uint32_t>{3} && task.vectors.at(0xBC) == read->sections[2][0].vectors.at(0xBC),
			  "a task like another has its words and vectors but for what the lines change");
		const auto &objective = moreBack->sections[1][2];
		check(objective.vectors.at(0x60).inner == std::vector<std::vector<std::uint32_t>>{{1}} && objective.words[0x44 / 4] == 1 && objective.words[0] == read->sections[1][1].words[0],
			  "an objective like another, that needs the new task");
		check(moreBack->sections[0] == read->sections[0] && moreBack->sections[3] == read->sections[3], "the rest as it was");
	}
	// Named records: what needs them says their names, which may come after.
	std::string named = text;
	const auto put = [&](const std::string &section, const std::string &record) { named.insert(named.find("\n}\n", named.find("\n" + section + " {")) + 1, record); };
	put("groups", "\tgroup pens like @0 {\n\t}\n");
	put("areas", "\tarea yard like @0 {\n\t\tgroups [[pens], [0 pens]]\n\t}\n");
	put("tasks", "\ttask onward like @0 {\n\t\ttype reach\n\t\tareas [yard]\n\t}\n");
	put("objectives", "\tobjective leave like @1 {\n\t\tneeds [[onward], [0 onward]]\n\t}\n\tobjective second like leave {\n\t}\n");
	dsl::Messages naming;
	const auto byName = dsl::compileMsnd(dsl::read("m.mission", named, naming), naming);
	check(byName && byName->sections[1].size() == 4 && byName->sections[1][2].vectors.at(0x60).inner == std::vector<std::vector<std::uint32_t>>{{1}, {0, 1}} &&
			  byName->sections[1][3] == byName->sections[1][2] && byName->sections[2][1].vectors.at(0xD8).words == std::vector<std::uint32_t>{1} &&
			  byName->sections[3][1].vectors.at(0x10).inner == std::vector<std::vector<std::uint32_t>>{{1}, {0, 1}},
		  "records by name, before and after they are written: " + (naming.all().empty() ? std::string() : naming.all().front().text));
	// follows by an objective's name: its variable.
	std::string following = named;
	following.insert(following.find("\t\tneeds [[onward]"), "\t\tfollows [second]\n");
	dsl::Messages followed;
	const auto after = dsl::compileMsnd(dsl::read("m.mission", following, followed), followed);
	check(after && after->sections[1][2].vectors.at(0x84).words == std::vector<std::uint32_t>{after->sections[1][3].words[0x30 / 4]},
		  "an objective that comes first, by its name: " + (followed.all().empty() ? std::string() : followed.all().front().text));
	// Regions by the names the maps beside it give them.
	const std::map<std::uint32_t, std::string> regions{{6, "yard"}};
	const std::string byRegion = dsl::decompileMsnd(*read, "TEST-00001", "GAME/RUN/X", pin, {}, regions);
	dsl::Messages regional;
	const auto withRegions = dsl::compileMsnd(dsl::read("m.mission", byRegion, regional), regional, regions);
	check(byRegion.contains("regions [\"yard\" \"yard\"]") && withRegions && dsl::writeMsnd(*withRegions) == bytes, "regions by their names, through source to the same bytes");
	dsl::Messages unknownRegion;
	check(!dsl::compileMsnd(dsl::read("m.mission", byRegion, unknownRegion), unknownRegion), "a region's name without the maps that give it is an error");
	for (const auto &[what, from, to] : {std::tuple{"a name that no record has", "needs [[onward]", "needs [[gone]"}, std::tuple{"a name twice", "task onward like", "task leave like"},
										 std::tuple{"like a name that no record has", "like leave {", "like nobody {"}}) {
		std::string bad = named;
		bad.replace(bad.find(from), std::string_view(from).size(), to);
		dsl::Messages wrong;
		check(!dsl::compileMsnd(dsl::read("m.mission", bad, wrong), wrong), std::string(what) + " is an error");
	}
	for (const auto &[what, like] : {std::pair{"like a record not yet there", "\ttask like @1 {\n\t}\n"}, std::pair{"a record without words", "\ttask {\n\t\ttype reach\n\t}\n"}}) {
		std::string bad = text;
		bad.insert(bad.find("\n}\n", bad.find("\ntasks {")) + 1, like);
		dsl::Messages wrong;
		check(!dsl::compileMsnd(dsl::read("m.mission", bad, wrong), wrong), std::string(what) + " is an error");
	}
	// An objective that earns 25 and takes 10 of influence away, and is a bonus.
	std::string edited = text;
	edited.replace(edited.find("earns (0, 0)"), 12, "earns (25, -10)");
	edited.replace(edited.find("rank primary"), 12, "rank bonus");
	dsl::Messages told;
	const auto changed = dsl::compileMsnd(dsl::read("m.mission", edited, told), told);
	check(!told.failed() && changed && changed->sections[1][0].words[0x80 / 4] == 0xFFF60019u && changed->sections[1][0].words[0x44 / 4] == 0x10u, "fields by name are written to their words");
	for (const auto &[what, from, to] : {std::tuple{"a record of other words", "words [_", "words [_ 0x00000001"}, std::tuple{"a field twice", "tasks (16, 0)", "tasks (16, 0)\n\t\ttasks (1, 1)"},
										 std::tuple{"a field without its _", "words [_", "words [0x00000000"}, std::tuple{"a _ without its field", "\t\ttasks (16, 0)\n", "\n"},
										 std::tuple{"earnings beyond 16 bits", "earns (0, 0)", "earns (40000, 0)"}, std::tuple{"a rank that is none", "rank primary", "rank first"},
										 std::tuple{"a type beyond five bits", "type script rest", "type 32 rest"}, std::tuple{"a kind that is none", "type script rest", "type stab rest"},
										 std::tuple{"a rest with the field's bits", "type script rest 0x00000000", "type script rest 0x00000001"},
										 std::tuple{"a vector where the record has none", "at 0xBC", "at 0xBD"}, std::tuple{"a section twice", "groups {", "areas {"},
										 std::tuple{"a section that is none", "section 0 {", "section 7 {"}, std::tuple{"a named section by its number", "objectives {", "section 1 {"},
										 std::tuple{"a named vector by its place", "regions [6 6]", "at 0x54 [6 6]"}, std::tuple{"a record by another's word", "\ttask {", "\tobjective {"}}) {
		std::string broken = text;
		const auto at = broken.find(from);
		check(at != std::string::npos, std::string("in the source: ") + from);
		if (at == std::string::npos) {
			continue;
		}
		broken.replace(at, std::string_view(from).size(), to);
		dsl::Messages bad;
		check(!dsl::compileMsnd(dsl::read("m.mission", broken, bad), bad), std::string(what) + " is an error");
	}
	std::size_t taken = 0;
	for (std::size_t size = 0; size < bytes.size(); ++size) {
		taken += dsl::readMsnd(std::span(bytes).first(size)).has_value();
	}
	for (std::size_t at = 0; at < bytes.size(); ++at) {
		auto broken = bytes;
		broken[at] = std::byte{0xFF};
		if (const auto part = dsl::readMsnd(broken)) {
			(void)dsl::writeMsnd(*part);
		}
	}
	check(taken == 0, "a mission cut short is refused, and corrupt bytes read without harm");
}

// A made-up entry of maps: the head's vectors, a tree, two maps, one with routes whose items hold points.
dsl::Aimm madeUpMaps() {
	dsl::Aimm out;
	out.head.assign(18, 0);
	out.head[2] = 0x12345678;
	out.headVectors[0x28] = {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}, {}};
	out.headVectors[0x38] = {{0xAA, 0xBB, 1, 2, 3, 4, 5, 6, 7, 8}, {}};  // room for a box when it goes after the tree
	out.treeAt = 0x48 + 4 * (16 + 10);
	out.tree = {std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5}, std::byte{6}};
	for (std::uint32_t i = 0; i < 2; ++i) {
		dsl::AimmMap map;
		map.words.assign(0x168 / 4, i + 1);
		for (const std::uint32_t field : {0x20u, 0x30u, 0x40u, 0x50u, 0x64u, 0x84u, 0x94u, 0xC4u, 0xD4u}) {
			std::fill_n(map.words.begin() + field / 4, 4, 0u);
		}
		map.vectors[0x50] = {{0x100 | i, 0x102, 0, 0, 0, 0, 0, 0}, {}};  // a region, whose number has its map in the low six bits
		if (i == 0) {
			std::vector<std::uint32_t> routes(2 * 8, 7);
			std::fill_n(routes.begin() + 4, 4, 0u);
			std::fill_n(routes.begin() + 12, 4, 0u);
			map.vectors[0x84] = {routes, {{0x11, 0x12, 0x13}, {}}};
		}
		for (const std::uint32_t field : {0x20u, 0x30u, 0x40u, 0x50u, 0x64u, 0x84u, 0x94u, 0xC4u, 0xD4u}) {
			(void)map.vectors[field];  // every vector is there, if empty
		}
		out.maps.push_back(map);
	}
	(void)out.headVectors[0x18];
	return out;
}

void maps() {
	const auto bytes = dsl::writeAimm(madeUpMaps());
	check(bytes.has_value(), "a made-up entry of maps is written");
	if (!bytes) {
		return;
	}
	const auto read = dsl::readAimm(*bytes);
	check(read && *read == madeUpMaps(), "and read as it was made");
	const dsl::Pin pin{"SP.ZDB", "made.up", "AIMm", std::string(64, '0')};
	const std::string text = read ? dsl::decompileAimm(*read, "TEST-00001", "GAME/RUN/X", pin) : "";
	dsl::Messages messages;
	const auto again = dsl::compileAimm(dsl::read("a.mission", text, messages), messages);
	const auto through = again ? dsl::writeAimm(*again) : std::unexpected(std::string());
	check(!messages.failed() && through && *through == *bytes, "through source to the same bytes:\n" + text);

	// The head's vectors grow: the boxes stay at 48 and the tree where it was, the others go after it.
	auto moved = madeUpMaps();
	moved.headVectors[0x38].words.push_back(0xCC);
	const auto after = dsl::writeAimm(moved);
	check(after && get(*after, 0x28) == 0x48 && get(*after, 4) == *moved.treeAt && get(*after, 0x38) > *moved.treeAt && dsl::readAimm(*after) == moved,
		  "the head's other vectors go after the tree when they grow");
	auto crowded = madeUpMaps();
	crowded.headVectors[0x28].words.resize(16 + 24, 9);
	check(!dsl::writeAimm(crowded), "boxes for more maps than there is room for before the tree are an error");
	// A map like the second, with its box, its regions renumbered for it.
	dsl::Messages growing;
	const auto more = dsl::compileAimm(dsl::read("a.mission", text + "\nmap like @1 {\n}\n", growing), growing);
	const auto moreBytes = more ? dsl::writeAimm(*more) : std::unexpected(std::string("not compiled"));
	const auto moreBack = moreBytes ? dsl::readAimm(*moreBytes) : std::unexpected(std::string());
	check(moreBack && moreBack->maps.size() == 3 && moreBack->maps[2].vectors.at(0x50).words[0] == 0x102 && moreBack->maps[2].words == madeUpMaps().maps[1].words &&
			  std::equal(moreBack->headVectors.at(0x28).words.begin() + 16, moreBack->headVectors.at(0x28).words.end(), madeUpMaps().headVectors.at(0x28).words.begin() + 8) &&
			  moreBack->headVectors.at(0x28).words.size() == 24 && moreBack->tree == madeUpMaps().tree,
		  "a map like another, with its box and its regions: " + (moreBytes ? std::string() : moreBytes.error()));
	dsl::Messages wrong;
	std::string elsewhere = text;
	elsewhere.replace(elsewhere.find("0x00000101"), 10, "0x00000102");
	check(!dsl::compileAimm(dsl::read("a.mission", elsewhere, wrong), wrong), "a region whose number says another map is an error");
	auto grown = madeUpMaps();
	grown.maps[1].vectors[0x50].words.push_back(0x103);
	const auto bigger = dsl::writeAimm(grown);
	check(bigger && bigger->size() == bytes->size() + 4 && dsl::readAimm(*bigger) == grown, "a map's vectors may grow");

	for (std::size_t size = 0; size < bytes->size(); ++size) {
		(void)dsl::readAimm(std::span(*bytes).first(size));
	}
	for (std::size_t at = 0; at < bytes->size(); ++at) {
		auto broken = *bytes;
		broken[at] = std::byte{0xFF};
		if (const auto part = dsl::readAimm(broken)) {
			(void)dsl::writeAimm(*part);
		}
	}
	check(true, "maps cut short or corrupt read without harm");
}

void actions() {
	dsl::Actions made;
	made.head = 0x727A2F00;
	for (std::uint32_t i = 0; i < 3; ++i) {
		made.records.emplace_back(25, i);
	}
	const auto bytes = dsl::writeActions(made);
	check(bytes.size() == 0x14 + 3 * 4 + 3 * 100 && get(bytes, 4) == 0x20 && get(bytes, 0x14) == 0x20 && get(bytes, 0x1C) == 0x20 + 200, "a head, the places of the records, the records");
	const auto read = dsl::readActions(bytes);
	check(read && *read == made, "read as it was made");
	const dsl::Pin pin{"COMMON.ZDB", "made.up", "ACTN", std::string(64, '0')};
	dsl::Messages messages;
	const auto again = dsl::compileActions(dsl::read("a.mission", dsl::decompileActions(made, "TEST-00001", "GAME/RUN/X", pin), messages), messages);
	check(!messages.failed() && again && *again == made, "through source");
	dsl::Messages bad;
	check(!dsl::compileActions(dsl::read("a.mission", "action [0x1 0x2]\n", bad), bad), "an action of other than 25 words is an error");
	for (std::size_t size = 0; size < bytes.size(); ++size) {
		check(!dsl::readActions(std::span(bytes).first(size)), "cut short at " + std::to_string(size) + " is refused");
	}
}

void universe() {
	// Made up: words 0 to 3, three lights, an ambient color, and at 180 the place of an object with the fog.
	std::vector<std::byte> entry(0x200 + 0x1BC);
	for (std::size_t i = 0; i < entry.size(); ++i) {
		entry[i] = static_cast<std::byte>(i * 7);
	}
	const auto real = [&](std::size_t at, float value) { put(entry, at, std::bit_cast<std::uint32_t>(value)); };
	for (std::size_t i = 0; i < 3; ++i) {
		real(0x40 + 0x10 * i, -1.5f * static_cast<float>(i));
		real(0x70 + 0x10 * i, 0.25f);
	}
	real(0xA0, 0.1f);
	put(entry, 0x180, 0x200);
	real(0x200 + 0x1B4, 30);
	real(0x200 + 0x1AC, 400);
	real(0x200 + 0x1B8, 400);
	real(0x200 + 0x1B0, 500);
	const dsl::Pin pin{"LEVEL.ZDB", "made.up", "UNIV", std::string(64, '0')};
	const auto text = dsl::decompileUniverse(entry, "TEST-00001", "GAME/RUN/X", pin);
	check(text && text->contains("light 2 toward (-1.5, ") && text->contains("fog from 30 to 400 color (") && text->contains(" far 500\n"), "lights and fog as source:\n" + text.value_or(""));
	dsl::Messages messages;
	const auto again = text ? dsl::compileUniverse(dsl::read("u.mission", *text, messages), entry, messages) : std::nullopt;
	check(!messages.failed() && again && *again == entry, "laid over its base, the same bytes");
	std::string edited = text.value_or("");
	edited.replace(edited.find("fog from 30"), 11, "fog from 20");
	dsl::Messages told;
	const auto other = dsl::compileUniverse(dsl::read("u.mission", edited, told), entry, told);
	check(other && std::bit_cast<float>(get(*other, 0x200 + 0x1B4)) == 20.0f && std::equal(other->begin(), other->begin() + 0x200 + 0x1B4, entry.begin()), "an edit changes its word and nothing else");
	for (const std::string bad : {"fog from 500 to 400 color (1, 1, 1) far 500\n", "light 4 toward (1, 1, 1) color (1, 1, 1)\n", "ambient (1, 1)\n", "sky blue\n"}) {
		dsl::Messages wrong;
		check(!dsl::compileUniverse(dsl::read("u.mission", bad, wrong), entry, wrong), "an error: " + bad);
	}
	dsl::Messages short_;
	check(!dsl::compileUniverse(dsl::read("u.mission", "ambient (1, 1, 1)\n", short_), std::span(entry).first(0x50), short_), "a base too short for its lights");
}

// Made up: two characters, one with weapons and a table at 4B8, gear, a record, mounts and an odd tail.
dsl::Characters madeUpCharacters() {
	dsl::Characters out;
	out.head.assign(0x70 / 4, 0);
	out.head[1] = 0x3F266666;
	out.head[0x64 / 4] = 13;
	for (std::uint32_t i = 0; i < 2; ++i) {
		dsl::Character one;
		one.words.assign(0x4D4 / 4, 0);
		one.words[0] = 0x100 + i;
		for (const std::uint32_t field : {0x32Cu, 0x2C4u, 0x340u, 0x300u, 0x314u, 0x2ECu, 0x2D8u}) {
			one.vectors[field] = {};
		}
		if (i == 0) {
			one.vectors[0x300] = {{formats::nameHash("RIFLE"), formats::nameHash("SCOPE")}, 0};
			one.vectors[0x32C] = {{0, 1, 2}, 4};
			one.vectors[0x2D8] = {{formats::nameHash("SKIN"), 0x1234}, 0};
			one.vectors[0x2EC] = {{formats::nameHash("SEAL")}, 0};
			one.words[1] = formats::nameHash("SKIN");
			one.words[0x3B8 / 4] = std::bit_cast<std::uint32_t>(0.5F);
			one.items = {{1, 2, 3, 4, 0}, {5, 6, 7, 8, 0}};
		} else {
			one.vectors[0x2D8] = {{1, 2, 3}, 0};  // an odd number, which is no pairs
			one.words[0x3B8 / 4] = 0x7FC00000;  // no number
		}
		out.characters.push_back(one);
	}
	out.gear = {std::vector<std::uint32_t>(9, 7)};
	out.gear[0][8] = 0;
	out.records = {{1, 2, 3, 4}};
	out.mounts.assign(0x80 / 4, 9);
	out.tail = {std::byte{1}, std::byte{2}, std::byte{3}};
	return out;
}

void characters() {
	const auto made = madeUpCharacters();
	const auto bytes = dsl::writeCharacters(made);
	const auto read = dsl::readCharacters(bytes);
	check(read && *read == made, "made-up characters are read as they were made: " + (read ? std::string() : read.error()));
	const dsl::Pin pin{"SP.ZDB", "made.up", "CHAR", std::string(64, '0')};
	const std::string text = dsl::decompileCharacters(made, "TEST-00001", "GAME/RUN/X", pin,
													  {{formats::nameHash("RIFLE"), "RIFLE"}, {formats::nameHash("SKIN"), "SKIN"}, {formats::nameHash("SEAL"), "SEAL"}});
	check(text.contains("carries [RIFLE #") && text.contains("gear [0 1 2] room +4") && text.contains("tail bytes 3 ") && text.contains("\tname #00000100\n\tmodel SKIN\n\tconcealment 0.5\n") &&
			  text.contains("textures [(SKIN, #00001234)]") && text.contains("team [SEAL]") && text.contains("at 0x2D8 [0x00000001 0x00000002 0x00000003]") &&
			  text.contains("concealment 0x7FC00000") && text.contains("words [_ _ 0x00000000"),
		  "what they are and carry by name:\n" + text);
	dsl::Messages messages;
	const auto again = dsl::compileCharacters(dsl::read("c.mission", text, messages), messages);
	check(!messages.failed() && again && dsl::writeCharacters(*again) == bytes, "through source to the same bytes");
	std::string edited = text;
	edited.replace(edited.find("carries [RIFLE"), 14, "carries [#12345678 RIFLE");
	dsl::Messages told;
	const auto other = dsl::compileCharacters(dsl::read("c.mission", edited, told), told);
	const auto grown = other ? dsl::readCharacters(dsl::writeCharacters(*other)) : std::unexpected(std::string());
	check(grown && grown->characters[0].vectors.at(0x300).words.size() == 3 && grown->characters[0].vectors.at(0x300).words[0] == 0x12345678 && grown->gear == made.gear && grown->tail == made.tail,
		  "a weapon added: the rest moves and reads back as it was");
	// One more character, like the first but with a rifle alone.
	dsl::Messages added;
	const auto more = dsl::compileCharacters(dsl::read("c.mission", text + "\ncharacter like @0 {\n\tcarries [RIFLE]\n\tconcealment 0.25\n}\n", added), added);
	const auto moreBack = more ? dsl::readCharacters(dsl::writeCharacters(*more)) : std::unexpected(std::string());
	check(moreBack && moreBack->characters.size() == 3 && moreBack->characters[2].vectors.at(0x300).words == std::vector<std::uint32_t>{formats::nameHash("RIFLE")} &&
			  std::bit_cast<float>(moreBack->characters[2].words[0x3B8 / 4]) == 0.25F && moreBack->characters[2].vectors.at(0x32C) == made.characters[0].vectors.at(0x32C) &&
			  moreBack->characters[2].items == made.characters[0].items && moreBack->characters[0] == made.characters[0] && moreBack->gear == made.gear,
		  "a character like another, but for what its lines change: " + (added.all().empty() ? std::string() : added.all().front().text));
	dsl::Messages early;
	check(!dsl::compileCharacters(dsl::read("c.mission", text + "\ncharacter like @2 {\n}\n", early), early), "a character like one not yet there is an error");
	for (const auto &[what, from, to] : {std::tuple{"weapons as words", "\tcarries [RIFLE", "\tat 0x300 [0x00000001] \n\tcarries [RIFLE"}, std::tuple{"a gear of other words", "gear [0x00000007", "gear [0x00000007 0x00000001"},
										 std::tuple{"room that is no whole word", "room +4", "room +3"}, std::tuple{"something else", "mounts [", "mount ["},
										 std::tuple{"a _ without its line", "\tconcealment 0.5\n", "\n"}, std::tuple{"a line twice", "\tmodel SKIN\n", "\tmodel SKIN\n\tmodel SKIN\n"},
										 std::tuple{"textures not in pairs", "(SKIN, #00001234)", "(SKIN)"}, std::tuple{"a concealment that is no number", "concealment 0.5", "concealment SEAL"}}) {
		std::string broken = text;
		broken.replace(broken.find(from), std::string_view(from).size(), to);
		dsl::Messages bad;
		check(!dsl::compileCharacters(dsl::read("c.mission", broken, bad), bad), std::string(what) + " is an error");
	}
	for (std::size_t size = 0; size < bytes.size(); size += 3) {
		(void)dsl::readCharacters(std::span(bytes).first(size));
	}
	for (std::size_t at = 0; at < bytes.size(); at += 2) {
		auto broken = bytes;
		broken[at] = std::byte{0xFF};
		if (const auto part = dsl::readCharacters(broken)) {
			(void)dsl::writeCharacters(*part);
		}
	}
}


dsl::ZrdrNode leaf(std::uint16_t type, std::uint32_t value) {
	dsl::ZrdrNode node;
	node.type = type;
	(type & 0x7F) == 3 ? node.string = value : node.value = value;
	return node;
}

// A made-up tree: strings in the order of first use but one that no node names, a type with a flag, a float, a negative
// number, a list in a list and an empty one.
dsl::Zrdr madeUpZrdr() {
	dsl::Zrdr out;
	out.head.assign(14, 0);
	out.head[5] = 1;
	out.strings = {"first", "unused", "second"};
	out.top.type = 0x84;
	dsl::ZrdrNode inner;
	inner.children = {leaf(3, 2), leaf(2, std::bit_cast<std::uint32_t>(1.5F)), leaf(0x81, static_cast<std::uint32_t>(-7))};
	dsl::ZrdrNode empty;
	out.top.children = {leaf(3, 0), inner, empty, leaf(3, 0)};
	return out;
}

void settings() {
	const auto made = madeUpZrdr();
	const auto bytes = dsl::writeZrdr(made);
	const auto read = dsl::readZrdr(bytes);
	check(read && *read == made, "a made-up ZRDR is read as it was made: " + (read ? std::string() : read.error()));
	const dsl::Pin pin{"SP.ZDB", "made.rdr", "ZRDR", std::string(64, '0')};
	const std::string text = dsl::decompileZrdr(made, "TEST-00001", "GAME/RUN/X", pin);
	check(text.contains("tree 132 {") && text.contains("comment \"unused\"") && text.contains("1.5\n") && text.contains("-7 as 129") && !text.contains("strings ["),
		  "the tree as source:\n" + text);
	dsl::Messages messages;
	const auto again = dsl::compileZrdr(dsl::read("z.mission", text, messages), messages);
	check(!messages.failed() && again && dsl::writeZrdr(*again) == bytes, "a ZRDR through source to the same bytes" + (messages.all().empty() ? std::string() : ": " + messages.all().front().text) + (again && !(*again == made) ? std::string(" (other parts)") : std::string()));
	auto other = made;
	other.strings = {"second", "first", "unused"};
	for (auto *node : {&other.top.children[0], &other.top.children[3]}) {
		node->string = 1;
	}
	other.top.children[1].children[0].string = 0;
	const std::string table = dsl::decompileZrdr(other, "TEST-00001", "GAME/RUN/X", pin);
	dsl::Messages told;
	const auto ordered = dsl::compileZrdr(dsl::read("z.mission", table, told), told);
	check(table.contains("strings [") && ordered && dsl::writeZrdr(*ordered) == dsl::writeZrdr(other), "strings in an order of their own are said and kept:\n" + table);
	std::string longer = text;
	for (auto at = longer.find("\"first\""); at != std::string::npos; at = longer.find("\"first\"", at)) {
		longer.replace(at, 7, "\"first and more\"");
	}
	dsl::Messages moved;
	const auto grown = dsl::compileZrdr(dsl::read("z.mission", longer, moved), moved);
	const auto back = grown ? dsl::readZrdr(dsl::writeZrdr(*grown)) : std::unexpected(std::string());
	check(back && back->strings[0] == "first and more" && back->top == made.top, "a longer string: the tree moves and reads back as it was");
	for (const auto &[what, from, to] : {std::tuple{"two nodes on a line", "\t\"second\"", "\t\"second\" 4"}, std::tuple{"a type of another kind", "-7 as 129", "-7 as 130"},
										 std::tuple{"a head too short", "head [0x00000000 ", "head ["}}) {
		std::string broken = text;
		broken.replace(broken.find(from), std::string_view(from).size(), to);
		dsl::Messages bad;
		check(!dsl::compileZrdr(dsl::read("z.mission", broken, bad), bad), std::string(what) + " is an error");
	}
	for (std::size_t size = 0; size < bytes.size(); ++size) {
		check(!dsl::readZrdr(std::span(bytes).first(size)), "a ZRDR cut short at " + std::to_string(size) + " is an error");
	}
	for (std::size_t at = 0; at < bytes.size(); ++at) {
		auto broken = bytes;
		broken[at] = std::byte{0xFF};
		if (const auto part = dsl::readZrdr(broken)) {
			(void)dsl::writeZrdr(*part);
		}
	}
}

}  // namespace

// A minus after a word and a space is a sign; against the word, as in a disc's name, it is not.
void minus() {
	dsl::Messages messages;
	const auto mission = dsl::read("m.mission", "game UCUS-98645\nvalue -1\n", messages);
	check(mission.forms.size() == 2 && mission.forms[0].items.size() == 4 && mission.forms[0].items[2].is("-") && mission.forms[0].items[3].text == "98645" &&
			  mission.forms[1].items.size() == 2 && mission.forms[1].items[1].text == "-1",
		  "a disc's name keeps its minus, and a value after a word is negative");
}

// A decompiled source names its disc as the tool writes it, and that is read back, as the tool reads it, before it is compiled.
void origin() {
	const dsl::Zanm base = settled();
	const auto bytes = dsl::writeZanm(base);
	const dsl::Pin pin{"Z1A_INS.ZDB", "z1a_ins.rdr", "ZANM", std::string(64, 'a')};
	const std::string text = dsl::decompile(base, "UCUS-98645", "PSP_GAME/USRDIR/RUN/MADE_UP", pin);
	dsl::Messages messages;
	const auto mission = dsl::read("z.mission", text, messages);
	const auto origin = dsl::originOf(mission, messages, true);
	check(origin && origin->game == "UCUS-98645" && origin->base == "PSP_GAME/USRDIR/RUN/MADE_UP" && origin->pin.file == pin.file && origin->pin.entry == pin.entry &&
			  origin->pin.type == pin.type && origin->pin.hash == pin.hash,
		  "a decompiled source says its disc, base and pin, and they are read back: " + (messages.all().empty() ? std::string() : messages.all().front().text));
	const auto again = messages.failed() ? std::nullopt : dsl::compile(mission, base, messages);
	check(again && dsl::writeZanm(*again) == bytes, "and it compiles back to the same bytes");
}

int main() {
	minus();
	origin();
	settings();
	characters();
	universe();
	actions();
	maps();
	missions();
	variables();
	roundTrip();
	throughSource();
	places();
	scriptWords();
	hostile();
	return failures == 0 ? 0 : 1;
}
