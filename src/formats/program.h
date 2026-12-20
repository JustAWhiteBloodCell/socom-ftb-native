#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "disc/disc.h"
#include "formats/scenes.h"
#include "formats/script.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// The scripts of a ZANM entry, docs/re/gameplay-script.md.

// Commands by their names. The values are Fireteam Bravo 2's numbers, which serve as the numbers all games share: a game's
// CommandWords maps its own onto them (docs/design/games.md).
enum class Op : std::uint16_t {
	False = 0x03, If = 0x04, ElseIf = 0x05, Else = 0x06, EndIf = 0x07, Random = 0x0C, Wait = 0x11, WaitUntil = 0x12, While = 0x2C, EndWhile = 0x2D, Expression = 0x30, Loop = 0x10, Sound = 0x21,
	Break = 0x31, CallAnimation = 0x32, StopAnimation = 0x33, InvalidateAnimation = 0x36, CallSequence = 0x37, StopSequence = 0x38, Program = 0x44, FlashPlay = 0x55, FlashStop = 0x56,
	Region = 0x5A, Message = 0x3C, Mark = 0xA9, Valve = 0x63, Debug = 0x7E, Active = 0x14, FromTo = 0x19, InState = 0x87, InView = 0x88, GoTo = 0x84, Macro = 0x8A, Motion = 0x1D, Cinema = 0x73, Place = 0x15, Rotate = 0x16, Timer = 0x3E, Fade = 0x4E, LookAt = 0x89, Fire = 0x40, Parameter = 0x8E, InRegion = 0x92, Play = 0x90, Say = 0x98, Signal = 0x97, State = 0x9A, Team = 0x9C, Paint = 0x8D, Comm = 0x7C,
};

struct Command {
	std::uint16_t number = 0;               // the shared number: an Op, or one that is not known here
	std::vector<std::uint32_t> operands;    // without conditions
	std::vector<Command> conditions;        // of If, ElseIf, While and WaitUntil
	// Where it leads, as a place in the block: from If, ElseIf and Else to the next arm or the end, from While to its end and back, from Break to the end.
	std::uint32_t next = 0;
	std::uint32_t end = 0;  // of ElseIf and Else: the EndIf, for who comes there from the arm before
	bool is(Op op) const { return number == static_cast<std::uint16_t>(op); }
};

struct Block {
	std::uint32_t name = 0;   // a hash
	bool starts = false;      // with its script, and not only when it is called
	std::vector<Command> commands;
};

struct Script {
	std::uint32_t name = 0;   // a hash
	bool starts = false;      // when the entry is loaded
	std::vector<std::uint32_t> symbols;  // hashes, which operands number
	std::vector<Block> blocks;
	std::vector<std::uint32_t> objects = {};  // hashes, which operands number too; 0 for none
	std::size_t scenes = 0;                   // which of the files of scenes it is from, from 1; 0: from none
	std::size_t motions = 0;                  // where in the program those begin that operands number
	std::uint32_t dialog = 0;                 // the hash of the name of the dialog whose module it is in, of a scene of menus; 0: of the entry
};

// What Say names, and Sound where it has words: which sound of the list that is, and how long it takes.
struct Line {
	std::uint32_t sound = 0;
	float seconds = 0;
	std::uint32_t text = 0;  // the hash of what is said, or 0
	float shown = 0;         // and how many seconds that is seen
};

struct Program {
	std::vector<Script> scripts;
	std::vector<Motion> motions = {};         // of all its scripts
	std::map<std::uint32_t, Line> lines = {};  // by the names in the scripts. Not of the entry
};

// The names that the scripts' Say have, as places among the symbols of a script.
[[nodiscard]] std::vector<std::uint32_t> linesOf(const Script &script, const Command &command);

// How one game numbers its commands on the disc, and what differs in their layouts.
class CommandWords {
public:
	struct Range {
		std::uint16_t first = 0, last = 0;  // numbers on the disc
		std::uint16_t onto = 0;             // the shared number of first; the others follow it
	};
	// A number in none of the ranges is a command of that game alone.
	static constexpr std::uint16_t kOwn = 0x8000;

	CommandWords(std::vector<Range> ranges, std::size_t waitUntilWords) : ranges_(std::move(ranges)), waitUntilWords_(waitUntilWords) {}
	// The shared number of one on the disc, or kOwn with it.
	[[nodiscard]] std::uint16_t shared(std::uint16_t number) const;
	// The operand words of WAIT_UNTIL before its conditions.
	[[nodiscard]] std::size_t waitUntilWords() const { return waitUntilWords_; }

private:
	std::vector<Range> ranges_;
	std::size_t waitUntilWords_ = 0;
};

// Fireteam Bravo 2's: every number as it is, and WAIT_UNTIL with two words, how often it looks and 0.
[[nodiscard]] CommandWords ftb2Words();

// The scripts of an entry, numbered as a game's table says.
[[nodiscard]] std::expected<Program, Error> readProgram(std::span<const std::byte> entry, const CommandWords &table);
// The same with Fireteam Bravo 2's table, for what only that game reads: its menus, and overrides.
[[nodiscard]] std::expected<Program, Error> parseProgram(std::span<const std::byte> entry);
// readProgram with the scripts of the modules of a scene of menus, one for each dialog, as Fireteam Bravo 1's are (docs/re/ftb1.md).
// Motions are the entry's own only.
[[nodiscard]] std::expected<Program, Error> readScene(std::span<const std::byte> entry, const CommandWords &table);

// The blocks that run at all, by their script's name and their place in it: those that start with a script that starts by itself or that a
// block that runs calls; the last of those that wait of one that such a block shows as a scene, which runs as the scene ends; and those that a
// block that runs calls by their name. A script that nothing reaches so does not run, though it is there (docs/re/story.md).
[[nodiscard]] std::set<std::pair<std::uint32_t, std::size_t>> reached(const Program &program);

// Where the track of a scene leaves an object of that name: the end of the first OBJECT_MOTION, in a block that runs (of reached), that moves it.
// Nothing if none does. docs/re/characters.md
[[nodiscard]] std::optional<Placing> sceneEnd(const Program &program, const std::set<std::pair<std::uint32_t, std::size_t>> &reached, std::uint32_t name);

// A VALV entry: names of variables and the values they start with.
[[nodiscard]] std::expected<std::vector<std::pair<std::uint32_t, std::uint32_t>>, Error> parseVariables(std::span<const std::byte> entry);

}  // namespace socom::formats
