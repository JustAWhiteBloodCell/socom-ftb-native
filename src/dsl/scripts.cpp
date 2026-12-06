#include "dsl/scripts.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <set>

#include "formats/names.h"

namespace socom::dsl {

namespace {

constexpr std::uint16_t kIf = 0x04, kElseIf = 0x05, kElse = 0x06, kEndIf = 0x07, kWaitUntil = 0x12, kWhile = 0x2C, kEndWhile = 0x2D;
// The low half of WHILE's word: 1 without conditions, 0 with, in all 1,102 on FTB2; and the flags of all six, 2 in all 32,467.
constexpr std::uint32_t kWithout = 1;
constexpr std::uint8_t kStructure = 2;

// PLACE (15) and TURN (16): an object of the script in the high half of the first word, 1 or 2 in the low, then three floats
// (docs/re/characters.md, Where the player starts). Other first words of theirs are not known, and stay op lines.
constexpr std::uint16_t kPlace = 0x15, kTurn = 0x16;
// The language's own words player and this are also the symbols of those names: the player, whom the scripts place, and
// the script itself, which STOP_ANIMATION names so (docs/re/gameplay-script.md).
constexpr std::string_view kPlayer = "player", kThis = "this";

// Commands with words of their own (docs/re/gameplay-script.md, Commands), where their words are of a form the spec knows.
constexpr std::uint16_t kChance = 0x0C, kWait = 0x11, kObjectState = 0x14, kExpression = 0x30, kCallScript = 0x32, kStopScript = 0x33, kCallSequence = 0x37,
						kStopSequence = 0x38, kValve = 0x63;
// WAIT's kinds: seconds, the same in its second form, frames, and seconds and a random share of more.
constexpr std::uint32_t kSeconds = 0x09, kSecondsToo = 0x0A, kFrames = 0x10, kSecondsMore = 0x29;
// The script itself, among the objects of OBJECT_ACTIVE_STATE.
constexpr std::uint32_t kItself = 0xF9;
// CALL_ANIMATION: the symbol in the top byte of its first word, and in the rest the flag to wait until it is over.
constexpr std::uint32_t kCallWaits = 0x200;
// VALVE's kinds, by the low byte: compare, or change; the next byte says where the value comes from.
constexpr std::array<std::pair<std::uint32_t, std::string_view>, 7> kCompares{{{1, "!="}, {2, "=="}, {3, ">"}, {4, "<"}, {5, ">="}, {6, "<="}, {8, "has"}}};
constexpr std::array<std::pair<std::uint32_t, std::string_view>, 5> kChanges{{{0xB, "="}, {0xC, "+="}, {0xD, "-="}, {0xE, "*="}, {0xF, "|="}}};
constexpr std::uint32_t kNumber = 0x02, kOwn = 0x03, kVariable = 0x1A;
// AI commands with words of their own (docs/re/gameplay-ai.md): their operands name a character by a target of two words, a
// symbol of the script in the high half of the first with 1 in the low, or FFFF0000 for whom the script runs for, then FFFFFFFF,
// which the game writes over.
constexpr std::uint16_t kFalse = 0x03, kInState = 0x87, kInView = 0x88, kParam = 0x8E, kInRegion = 0x92, kSignal = 0x97;
constexpr std::uint32_t kBySymbol = 1, kSelf = 0xFFFF0000, kFound = 0xFFFFFFFF, kRegionTail = 0x100;
// SIGNAL: 2 holds someone from what they do of their own, 3 lets them go; words beyond the target are zeros, 8 in most.
constexpr std::uint32_t kHold = 2, kRelease = 3, kSignalWords = 8;
// What people say (98, docs/re/gameplay-script.md): flags in the low byte of the second operand (1 the script waits until the line is
// over, 4 it is said whether or not anyone is there, 20 on all), twice the number of lines in each of the next two bytes, the
// target, then the lines as symbols of the script in half words, the low one first.
constexpr std::uint16_t kSay = 0x98;
constexpr std::uint32_t kSayWaits = 0x1, kSayAnyhow = 0x4, kSayUsual = 0x20;
// A text for whoever made the game (7E, docs/re/ui-scripts.md, likely): 0, FFFFFFFF, then the text, ended by a zero and filled up with
// zeros to a word, and sometimes words of zeros more.
constexpr std::uint16_t kNote = 0x7E;
// ANIMATE (90, docs/re/gameplay-script.md): flags 1; in its fourth operand the seconds the script waits, in the eighth the number of
// actions in the low byte (04040400 above it in most, meaning unknown), the target in the ninth and tenth, 0, then the actions by
// their names' hashes.
constexpr std::uint16_t kAnimate = 0x90;
constexpr std::uint32_t kAnimateUsual = 0x04040400;
// GOTO (84, docs/re/gameplay-ai.md and gameplay-script.md): 0, the target, a speed, flags, then cells (x << 13 | z), as many as bits 2
// on of the flags say; with 20000 a route in their stead. 8000 somewhere near the cell, 10000 put there; bit 0 on in all.
constexpr std::uint16_t kGo = 0x84;
constexpr std::uint32_t kGoUsual = 0x1, kGoNear = 0x8000, kGoPut = 0x10000, kGoRoute = 0x20000, kCellShift = 13;
// MESSAGE (3C, docs/re/story.md and ui-hud.md): the box in operand 0 (0 the top, 1 the bottom), the seconds it is seen in 4, and
// from operand 10 the key of its text in the table, ended by a zero; the others zeros.
constexpr std::uint16_t kMessage = 0x3C;
constexpr std::size_t kMessageKey = 10;
// QUAD_ALIGN (01): words of zeros only, by its name to align what follows (likely). BREAK (31). LOOP (10): 1, then how many times,
// FFFFFFFF for ever (guess). HUD_NAVPOINT (A9, docs/re/ui-hud.md): a mark's name in 32 bytes, then 1 to hide it or 0 to show it.
constexpr std::uint16_t kAlign = 0x01, kLoop = 0x10, kBreak = 0x31, kMark = 0xA9;
constexpr std::size_t kMarkName = 8;
// EXPRESSION's parentheses.
constexpr std::uint32_t kOpen = 4, kClose = 5;
// UI_COMMAND (44, docs/re/ui-scripts.md): asks the program for something by the symbol in its first operand; what follows depends on
// it. HUD_TIMER (3E, docs/re/gameplay-script.md, read): 0 or 1, a kind, then seconds twice. STATE (9A, docs/re/gameplay-ai.md): 0, a
// state, the target or two zeros, then words that depend on the state.
constexpr std::uint16_t kAsk = 0x44, kTimer = 0x3E, kState = 0x9A;
// OBJECT_MOTION_FROM_TO (19, docs/re/actions.md), in the form doors have, flags 1 and 15 operands: what it turns in the high half
// of the first (FA what the script runs for) and how in the low (61 from how it is), a quaternion it turns from in 3 to 6, one it
// turns to in 7 to 10, and in how many seconds in 12. OBJECT_MOTION_SI_SCRIPT (1D, docs/re/scenes.md): the number of parts, then
// 15 words each, F00000, the track in the high half and the object of the script in the second byte of the second, zeros.
constexpr std::uint16_t kRotate = 0x19, kTracks = 0x1D;
constexpr std::uint32_t kRelative = 0x61, kOwnTarget = 0xFA, kPart = 0xF00000;
constexpr std::size_t kRotateWords = 15, kPartWords = 15;
// A script's links (docs/re/story.md, A call goes by the caller's links): as many as the byte at 3F of its record, at the place in 58, 12
// bytes each, the number of one of its symbols, a kind, then zeros. A call (32) or a stop (33) of a script does something only where
// the caller has a link of kind 0 to that symbol, as the game takes them when it loads the entry.
constexpr std::uint32_t kLinksAt = 0x58;
constexpr std::size_t kLinkCount = 0x3F, kLink = 12;
// BLUR3D (24, docs/re/effects.md): seven operands; all zeros set nothing, as all on the disc are. FIRE_WEAPON (40, effects.md, read in
// the game's handler): flags in the low byte of operand 0 (1 adds operands 4 to 6 to where it is fired from, 2 the place of whom the
// script runs for) and the symbol that names the weapon in its third byte; in operand 1 the object it is fired from and, in the second
// byte, the one at; a float in 2 for what is fired; 3 not read; 7 to 9 an offset from the target, or the way it is fired.
constexpr std::uint16_t kBlur = 0x24, kFire = 0x40;
// OBJECT_OPACITY_FROM_TO (1C, docs/re/scenes.md, gameplay-re): of flags 0, the script's object in the low half of 0 (F9 its own), the
// opacity at the start and the end, the change per second and the seconds, floats.
constexpr std::uint16_t kFade = 0x1C;
constexpr std::uint32_t kFadeOwn = 0xF9;
constexpr std::uint32_t kFirePlus = 0x1, kFireAroundSelf = 0x2;
// LIGHT (23, docs/re/effects.md, read in the game's handler): 16 operands, then its keys of reach (3 floats: a time and two values)
// and of color (8 floats), each list's count in the low half of operand 12 and 15 and its place, in bytes from the command, in the high
// half; reach first, to the end. The writer works out the counts and places.
constexpr std::uint16_t kLight = 0x23;
constexpr std::size_t kLightFixed = 16, kReachKey = 3, kColorKey = 8, kReachAt = 12, kColorKeysAt = 15;
// ai::MOVE (8C), ai::SETANIMSTATE (96), ai::EVENT (80) (docs/re/gameplay-ai.md, read in the game's handlers): operand 0 is which of
// the characters of the script's object. MOVE: a place in 1 to 3 in the frame of the object in 8, how far short of it in 7, the way in
// the low four bits of 9 (1 the only one read) and 40 to keep the character's height; 4 to 6 not read in way 1. SETANIMSTATE: the
// stance in 1, the number of a symbol that names it (gameplay-re: the game finds it by hash among its stances), whom in 2 and 3 (FFFF0000 operand 0's character, else a symbol with 1), 3 FFFFFFFF. EVENT: a place in 1 to 3, in the
// frame of the object in 6 with flag 80000, how far in 4 (20000) and how long in 5 (40000); its kind in the low 15 bits of 7.
constexpr std::uint16_t kMove = 0x8C, kAnimation = 0x96, kEvent = 0x80;
constexpr std::uint32_t kMoveWay = 0x1, kMoveLevel = 0x40, kEventReach = 0x20000, kEventLong = 0x40000, kEventOfObject = 0x80000;
// SOUND (docs/re/sound-list.md, likely): its flags, the symbol of the sound, two zeros, the object for flag 2 (FA the script's own),
// and the place for flag 4; 80 begins it, 100 ends it, 8 is where the effect is. Other flags are not known.
constexpr std::uint16_t kSound = 0x21;
constexpr std::uint32_t kSoundBegins = 0x80, kSoundEnds = 0x100, kAtObject = 0x2, kAtPlace = 0x4, kAtEffect = 0x8, kOwnObject = 0xFA;
// PARTICLE_SOURCE (docs/re/effects.md): a fixed part of at least 54 operands, then its colors of five floats each (a time, red,
// green, blue, alpha) and its sizes of two (a time, a factor), to its end. Where they begin, in bytes from the command, is in the
// high half of operand 51 and the low half of 52; the writer works those out.
constexpr std::uint16_t kParticles = 0x1E;
constexpr std::size_t kParticleFixed = 54, kColor = 5, kSize = 2, kColorsAt = 51, kSizesAt = 52;
// EXPRESSION's joins.
constexpr std::array<std::pair<std::uint32_t, std::string_view>, 3> kJoins{{{1, "not"}, {2, "and"}, {3, "or"}}};
constexpr std::uint32_t kObjectsAt = 0x44, kObjectCount = 0x3A, kObjectSize = 8;

// The symbol of each object of a script, where it has one of the script's own. Its lists follow as many symbols as the entry had.
std::vector<std::optional<std::uint32_t>> objectsOf(const Script &script, std::size_t symbolCount, const std::vector<std::uint32_t> &own) {
	std::vector<std::optional<std::uint32_t>> out;
	const auto table = script.places.find(kObjectsAt);
	const std::size_t symbols = 2 * symbolCount;
	if (table == script.places.end() || script.record.size() <= kObjectCount || table->second < symbols) {
		return out;
	}
	const std::size_t at = table->second - symbols, count = static_cast<std::size_t>(script.record[kObjectCount]);
	for (std::size_t i = 0; i < count && at + kObjectSize * (i + 1) <= script.lists.size(); ++i) {
		const auto number = static_cast<std::size_t>(script.lists[at + kObjectSize * i + 1]);
		out.push_back(number < own.size() ? std::optional(own[number]) : std::nullopt);
	}
	return out;
}

// The object that the first word of a PLACE or TURN names by a symbol that no other object of the script has.
std::optional<std::uint32_t> objectNamed(const std::vector<std::optional<std::uint32_t>> &objects, std::uint32_t word) {
	const std::size_t number = word >> 16;
	if (number >= objects.size() || !objects[number] || std::ranges::count(objects, objects[number]) != 1) {
		return std::nullopt;
	}
	return objects[number];
}

template <typename Table>
std::optional<std::string_view> wordOf(const Table &table, std::uint32_t value) {
	const auto found = std::ranges::find(table, value, &Table::value_type::first);
	return found != table.end() ? std::optional(found->second) : std::nullopt;
}

template <typename Table>
std::optional<std::uint32_t> valueOf(const Table &table, std::string_view word) {
	const auto found = std::ranges::find(table, word, &Table::value_type::second);
	return found != table.end() ? std::optional(found->first) : std::nullopt;
}

// The symbols, by their numbers in the script, that its calls and stops of scripts name.
void namedScripts(const std::vector<Command> &commands, std::set<std::uint32_t> &out) {
	for (const Command &command : commands) {
		if (command.number == 0x32 && !command.words.empty()) {
			out.insert(command.words[0] >> 24);
		} else if (command.number == 0x33 && command.words.size() == 1) {
			out.insert(command.words[0]);
		}
		if (command.conditions) {
			namedScripts(*command.conditions, out);
		}
	}
}

std::set<std::uint32_t> namedScripts(const Script &script) {
	std::set<std::uint32_t> out;
	for (const Block &block : script.blocks) {
		namedScripts(block.commands, out);
	}
	return out;
}

// A script's lists as all 12,961 with code on the disc have them: after its symbols at a multiple of 4, back to back in the order of their
// places, each as long as its count says (docs/re/story.md: the game sums those sizes as it loads), then only what fills up to its code.
// Moves the lists along after as many symbols as the script now has, from where they were after oldSymbols, every byte of them kept:
// the game sizes a list by where the next thing begins (the engine session, by a working entry of gameplay-re's), so what looks like
// padding is the list's too. With links, those beyond the table's count go in at its end, and what follows moves along. False, and
// nothing changed, where a list is not after the symbols.
bool relay(Script &script, std::size_t oldSymbols, const std::vector<std::byte> *links) {
	const std::size_t oldStart = (2 * oldSymbols + 3) / 4 * 4, symbols = 2 * script.symbols.size(), start = (symbols + 3) / 4 * 4;
	if (script.lists.size() < oldStart - 2 * oldSymbols || std::ranges::any_of(script.places, [&](const auto &place) { return place.second < oldStart; }) ||
		std::any_of(script.lists.begin(), script.lists.begin() + static_cast<std::ptrdiff_t>(oldStart - 2 * oldSymbols), [](std::byte b) { return b != std::byte{0}; })) {
		return false;
	}
	std::vector<std::byte> lists(start - symbols, std::byte{0});
	lists.insert(lists.end(), script.lists.begin() + static_cast<std::ptrdiff_t>(oldStart - 2 * oldSymbols), script.lists.end());
	std::map<std::uint32_t, std::uint32_t> places;
	for (const auto &[field, place] : script.places) {
		places[field] = static_cast<std::uint32_t>(place - oldStart + start);
	}
	if (links != nullptr) {
		const std::size_t count = script.record.size() > kLinkCount ? std::to_integer<std::size_t>(script.record[kLinkCount]) : 0;
		if (script.record.size() <= kLinkCount || links->size() < kLink * count) {
			return false;
		}
		const auto table = places.find(kLinksAt);
		// Without a table its links go after all the lists.
		const std::size_t at = table != places.end() ? table->second - symbols + kLink * count : lists.size(), added = links->size() - kLink * count;
		if (at > lists.size()) {
			return false;
		}
		lists.insert(lists.begin() + static_cast<std::ptrdiff_t>(at), links->begin() + static_cast<std::ptrdiff_t>(kLink * count), links->end());
		for (auto &[field, place] : places) {
			if (field != kLinksAt && place >= symbols + at) {
				place += static_cast<std::uint32_t>(added);
			}
		}
		if (table == places.end()) {
			places[kLinksAt] = static_cast<std::uint32_t>(symbols + at);
		}
		script.record[kLinkCount] = static_cast<std::byte>(links->size() / kLink);
	}
	script.lists = std::move(lists);
	script.places = std::move(places);
	return true;
}

// Gives the script a link of kind 0 to each symbol in wanted that it has none to: its table, grown, its lists laid out anew.
// An error if it would be too long.
std::optional<std::string> link(Script &script, const std::set<std::uint32_t> &wanted) {
	const std::size_t symbols = 2 * script.symbols.size();
	const auto table = script.places.find(kLinksAt);
	const std::size_t count = script.record.size() > kLinkCount ? std::to_integer<std::size_t>(script.record[kLinkCount]) : 0;
	std::vector<std::byte> links;
	if (count != 0) {
		if (table == script.places.end() || table->second < symbols || table->second - symbols + kLink * count > script.lists.size()) {
			return "its links are not in its lists";
		}
		const auto from = script.lists.begin() + static_cast<std::ptrdiff_t>(table->second - symbols);
		links.assign(from, from + static_cast<std::ptrdiff_t>(kLink * count));
	}
	std::vector<std::uint32_t> missing;
	for (const std::uint32_t symbol : wanted) {
		bool found = false;
		for (std::size_t i = 0; i < count; ++i) {
			found = found || (std::to_integer<std::uint32_t>(links[kLink * i]) == symbol && std::to_integer<std::uint32_t>(links[kLink * i + 1]) == 0);
		}
		if (!found) {
			missing.push_back(symbol);
		}
	}
	if (missing.empty()) {
		return std::nullopt;
	}
	if (count + missing.size() > 0xFF || script.record.size() <= kLinkCount || std::ranges::any_of(missing, [](std::uint32_t symbol) { return symbol > 0xFF; })) {
		return "too many links, or a symbol beyond the 256th";
	}
	for (const std::uint32_t symbol : missing) {
		std::vector<std::byte> one(kLink, std::byte{0});
		one[0] = static_cast<std::byte>(symbol);
		links.insert(links.end(), one.begin(), one.end());
	}
	if (!relay(script, script.symbols.size(), &links)) {
		return "its lists are not of the disc's form";
	}
	return std::nullopt;
}

// As few digits as read back to the same float, without an exponent, which the language has no way to write.
std::optional<std::string> shortest(std::uint32_t bits) {
	const float value = std::bit_cast<float>(bits);
	std::array<char, 64> out{};
	const auto [end, error] = std::to_chars(out.data(), out.data() + out.size(), value, std::chars_format::fixed);
	float back = 0;
	if (!std::isfinite(value) || error != std::errc{} || std::from_chars(out.data(), end, back).ec != std::errc{} || std::bit_cast<std::uint32_t>(back) != bits) {
		return std::nullopt;
	}
	return std::string(out.data(), end);
}

std::string hex(std::uint32_t value, int digits) {
	std::array<char, 16> text{};
	std::snprintf(text.data(), text.size(), "%0*X", digits, value);
	return text.data();
}

class Writer {
public:
	Writer(const Zanm &zanm, const std::map<std::uint32_t, std::string> &known) : zanm_(zanm), known_(known) {}

	std::string run(const std::string &game, const std::string &base, const Pin &pin) {
		line(0, "socom-mission 1");
		line(0, "game " + game);
		line(0, "base \"" + base + "\"");
		line(0, "pin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash);
		// True names stand alone; a name whose CRC-32 is not its hash is a label, and says the hash.
		std::vector<std::string> named;
		for (const std::uint32_t symbol : zanm_.symbols) {
			if (const auto found = known_.find(symbol); found != known_.end()) {
				named.push_back(formats::nameHash(found->second) == symbol ? found->second : found->second + " = #" + hex(symbol, 8));
			}
		}
		if (!named.empty()) {
			out_ += "\nnames {\n";
			for (std::size_t i = 0; i < named.size(); ++i) {
				out_ += (i % 8 == 0 ? "\t" : " ") + named[i] + (i + 1 < named.size() ? "," : "") + (i % 8 == 7 || i + 1 == named.size() ? "\n" : "");
			}
			out_ += "}\n";
		}
		out_ += "\n";
		list(0, "symbols", zanm_.symbols);
		for (std::size_t i = 0; i < zanm_.scripts.size(); ++i) {
			script(i);
		}
		return std::move(out_);
	}

private:
	std::string name(std::uint32_t hash) const {
		if (hash == formats::nameHash(kPlayer) || hash == formats::nameHash(kThis)) {
			return std::string(hash == formats::nameHash(kPlayer) ? kPlayer : kThis);
		}
		const auto found = known_.find(hash);
		return found != known_.end() ? found->second : "#" + hex(hash, 8);
	}

	void line(int depth, const std::string &text) { out_ += std::string(static_cast<std::size_t>(depth), '\t') + text + "\n"; }

	void list(int depth, const std::string &what, const std::vector<std::uint32_t> &hashes) {
		std::string text = what + " [";
		for (std::size_t i = 0; i < hashes.size(); ++i) {
			if (i > 0) {
				text += i % 8 == 0 ? "\n" + std::string(static_cast<std::size_t>(depth + 1), '\t') : " ";
			}
			text += name(hashes[i]);
		}
		line(depth, text + "]");
	}

	void script(std::size_t index) {
		const Script &script = zanm_.scripts[index];
		line(0, "");
		line(0, "script @" + std::to_string(index) + " {");
		std::vector<std::uint32_t> own;
		for (const std::uint16_t symbol : script.symbols) {
			own.push_back(symbol < zanm_.symbols.size() ? zanm_.symbols[symbol] : 0);
		}
		list(1, "symbols", own);
		objects_ = objectsOf(script, script.symbols.size(), own);
		own_ = own;
		for (const Block &block : script.blocks) {
			const std::uint32_t symbol = block.head[0];
			const std::string called = symbol < own.size() ? name(own[symbol]) : "@" + std::to_string(symbol);
			line(1, "sequence " + called + " mode 0x" + hex(block.head[1], 1) + " {");
			std::size_t at = 0;
			commands(2, block.commands, at, block.commands.size());
			line(1, "}");
		}
		line(0, "}");
	}

	// A symbol of the script by its number there.
	std::optional<std::string> symbolName(std::uint32_t number) const { return number < own_.size() ? std::optional(name(own_[number])) : std::nullopt; }

	// The parts of a PARTICLE_SOURCE: its fixed words with the places of its lists as zeros, and the lists, as floats; or nothing.
	struct Particles {
		std::vector<std::uint32_t> words;
		std::vector<std::vector<std::string>> colors, sizes;
	};
	static std::optional<Particles> particles(const Command &command) {
		const auto &w = command.words;
		if (command.number != kParticles || command.flags != kStructure || command.conditions || w.size() < kParticleFixed) {
			return std::nullopt;
		}
		const std::size_t colors = (w[kColorsAt] >> 16) / 4, sizes = (w[kSizesAt] & 0xFFFF) / 4;
		// From the command's first byte, its header being a word: an operand's place is one less.
		const std::size_t colorAt = colors == 0 ? w.size() : colors - 1, sizeAt = sizes == 0 ? w.size() : sizes - 1;
		if ((colors != 0 && (w[kColorsAt] >> 16) % 4 != 0) || (sizes != 0 && (w[kSizesAt] & 0xFFFF) % 4 != 0) || colorAt < kParticleFixed || sizeAt < kParticleFixed ||
			(colors != 0 && sizes != 0 && sizeAt < colorAt) || (colors != 0 && (std::min(sizeAt, w.size()) - colorAt) % kColor != 0) || (sizes != 0 && (w.size() - sizeAt) % kSize != 0) ||
			(colors != 0 && sizes != 0 && colorAt + (sizeAt - colorAt) != sizeAt)) {
			return std::nullopt;
		}
		Particles out;
		const std::size_t fixedEnd = std::min(colorAt, sizeAt);
		out.words.assign(w.begin(), w.begin() + static_cast<std::ptrdiff_t>(fixedEnd));
		out.words[kColorsAt] &= 0xFFFF;
		out.words[kSizesAt] &= 0xFFFF0000;
		const auto floats = [&](std::size_t from, std::size_t to, std::size_t each, std::vector<std::vector<std::string>> &into) {
			for (std::size_t at = from; at < to; at += each) {
				std::vector<std::string> one;
				for (std::size_t i = 0; i < each; ++i) {
					const auto value = shortest(w[at + i]);
					if (!value) {
						return false;
					}
					one.push_back(*value);
				}
				into.push_back(std::move(one));
			}
			return true;
		};
		// The lists follow each other to the end, colors first.
		const bool colorsFirst = colorAt <= sizeAt;
		if (colors != 0 && sizes != 0 && !colorsFirst) {
			return std::nullopt;
		}
		if ((colors != 0 && !floats(colorAt, sizes != 0 ? sizeAt : w.size(), kColor, out.colors)) || (sizes != 0 && !floats(sizeAt, w.size(), kSize, out.sizes))) {
			return std::nullopt;
		}
		if (colors == 0 && sizes == 0 && fixedEnd != w.size()) {
			return std::nullopt;
		}
		return out;
	}

	// A text of printable characters from a word on, ended by a zero, and the words of zeros after the one it ends in; or nothing.
	static std::optional<std::pair<std::string, std::size_t>> textFrom(const std::vector<std::uint32_t> &w, std::size_t first) {
		std::string text;
		std::optional<std::size_t> end;
		for (std::size_t i = 0; first + i / 4 < w.size(); ++i) {
			const auto c = static_cast<char>((w[first + i / 4] >> (8 * (i % 4))) & 0xFF);
			if (!end && c == '\0') {
				end = i;
			} else if (!end && (c < ' ' || c > '~')) {
				return std::nullopt;
			} else if (!end) {
				text += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
			} else if (c != '\0') {
				return std::nullopt;
			}
		}
		if (!end) {
			return std::nullopt;
		}
		return std::pair{text, w.size() - first - (*end / 4 + 1)};
	}

	// An object of the script by its number, by name where it has one of its own, else as object N.
	std::string objectText(std::uint32_t number) const {
		const auto named = objectNamed(objects_, number << 16);
		return named ? name(*named) : "object " + std::to_string(number);
	}

	// rotate WHAT from (X, Y, Z, W) to (X, Y, Z, W) in 0.2s [relative | mode M]
	std::optional<std::string> rotated(const Command &command) const {
		const auto &w = command.words;
		if (command.number != kRotate || command.flags != 1 || command.conditions || w.size() != kRotateWords || w[1] != 0 || w[2] != 0 || w[11] != 0 || w[13] != 0 ||
			w[14] != 0) {
			return std::nullopt;
		}
		std::vector<std::string> values;
		for (const std::size_t i : {3UZ, 4UZ, 5UZ, 6UZ, 7UZ, 8UZ, 9UZ, 10UZ, 12UZ}) {
			const auto value = shortest(w[i]);
			if (!value) {
				return std::nullopt;
			}
			values.push_back(*value);
		}
		const std::uint32_t what = w[0] >> 16, how = w[0] & 0xFFFF;
		const std::string target = what == kOwnTarget ? "this" : "object 0x" + hex(what, 4);
		return "rotate " + target + " from (" + values[0] + ", " + values[1] + ", " + values[2] + ", " + values[3] + ") to (" + values[4] + ", " + values[5] + ", " + values[6] + ", " +
			   values[7] + ") in " + values[8] + "s" + (how == kRelative ? " relative" : " mode 0x" + hex(how, 4));
	}

	// with [0x... ...], of words as they are.
	static std::string with(std::span<const std::uint32_t> words) {
		std::string out = " with [";
		for (std::size_t i = 0; i < words.size(); ++i) {
			out += (i == 0 ? "0x" : " 0x") + hex(words[i], 8);
		}
		return out + "]";
	}

	// The parts of a LIGHT: its fixed words with the counts and places of its keys as zeros, and the keys as floats; or nothing.
	struct Light {
		std::vector<std::uint32_t> words;
		std::vector<std::vector<std::string>> reach, colors;
	};
	static std::optional<Light> light(const Command &command) {
		const auto &w = command.words;
		if (command.number != kLight || command.flags != kStructure || command.conditions || w.size() < kLightFixed) {
			return std::nullopt;
		}
		Light out;
		std::size_t at = kLightFixed;
		for (const auto &[operand, each, into] : {std::tuple{kReachAt, kReachKey, &out.reach}, std::tuple{kColorKeysAt, kColorKey, &out.colors}}) {
			const std::size_t count = w[operand] & 0xFFFF, place = w[operand] >> 16;
			if (count == 0) {
				if (w[operand] != 0) {
					return std::nullopt;
				}
				continue;
			}
			// Its place counts the command's own word.
			if (place != 4 * (at + 1) || at + each * count > w.size()) {
				return std::nullopt;
			}
			for (std::size_t key = 0; key < count; ++key) {
				std::vector<std::string> values;
				for (std::size_t i = 0; i < each; ++i) {
					const auto value = shortest(w[at + each * key + i]);
					if (!value) {
						return std::nullopt;
					}
					values.push_back(*value);
				}
				into->push_back(std::move(values));
			}
			at += each * count;
		}
		if (at != w.size()) {
			return std::nullopt;
		}
		out.words.assign(w.begin(), w.begin() + static_cast<std::ptrdiff_t>(kLightFixed));
		out.words[kReachAt] = out.words[kColorKeysAt] = 0;
		return out;
	}

	// A target of two words, as its name or self.
	std::optional<std::string> target(std::uint32_t first, std::uint32_t second) const {
		if (second != kFound) {
			return std::nullopt;
		}
		if (first == kSelf) {
			return "self";
		}
		return (first & 0xFFFF) == kBySymbol ? symbolName(first >> 16) : std::nullopt;
	}

	// A value as a whole number where it is small, else as a float, where it reads back the same.
	static std::optional<std::string> amount(std::uint32_t value) {
		if (value < 0x800000) {
			return std::to_string(value);
		}
		const auto real = shortest(value);
		return real ? std::optional(real->contains('.') ? *real : *real + ".0") : std::nullopt;
	}

	// The AI commands with words, of flags 0.
	std::optional<std::string> aiWords(const Command &command) const {
		const auto &w = command.words;
		if (command.flags != 0 || command.conditions) {
			return std::nullopt;
		}
		switch (command.number) {
		case kParam: {
			if (w.size() != 5 || w[0] != 0) {
				return std::nullopt;
			}
			const auto who = target(w[3], w[4]);
			const std::uint32_t how = w[1] >> 16, which = w[1] & 0xFFFF;
			const auto compare = wordOf(kCompares, how), change = wordOf(kChanges, how);
			const auto value = amount(w[2]);
			if (!who || !value || (!compare && !change)) {
				return std::nullopt;
			}
			return std::string(change ? "set " : "") + "param " + std::to_string(which) + " of " + *who + " " + std::string(compare ? *compare : *change) + " " + *value;
		}
		case kSignal: {
			if (w.size() < 4 || w[0] != 0 || (w[1] != kHold && w[1] != kRelease) || std::any_of(w.begin() + 4, w.end(), [](std::uint32_t x) { return x != 0; })) {
				return std::nullopt;
			}
			const auto who = target(w[2], w[3]);
			return who ? std::optional(std::string(w[1] == kHold ? "hold " : "release ") + *who + (w.size() != kSignalWords ? " words " + std::to_string(w.size()) : "")) : std::nullopt;
		}
		case kNote: {
			if (w.size() < 3 || w[0] != 0 || w[1] != 0xFFFFFFFF) {
				return std::nullopt;
			}
			std::string text;
			std::size_t end = 0;
			for (std::size_t i = 0; i < 4 * (w.size() - 2); ++i) {
				const char c = static_cast<char>((w[2 + i / 4] >> (8 * (i % 4))) & 0xFF);
				if (c == '\0') {
					end = i;
					break;
				}
				if (c < ' ' || c > '~' || i + 1 == 4 * (w.size() - 2)) {
					return std::nullopt;
				}
				text += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
			}
			const std::size_t used = end / 4 + 1;
			for (std::size_t i = end; i < 4 * (w.size() - 2); ++i) {
				if (((w[2 + i / 4] >> (8 * (i % 4))) & 0xFF) != 0) {
					return std::nullopt;
				}
			}
			const std::size_t room = w.size() - 2 - used;
			return "note \"" + text + "\"" + (room != 0 ? " room " + std::to_string(room) : "");
		}
		case kGo: {
			if (w.size() < 6 || w[0] != 0 || (w[4] & kGoUsual) == 0) {
				return std::nullopt;
			}
			const auto who = target(w[1], w[2]);
			const auto speed = shortest(w[3]);
			const std::uint32_t flags = w[4], count = (flags >> 2) & 0xFF, rest = flags & ~(kGoUsual | 0x3FCu | kGoNear | kGoPut | kGoRoute);
			if (!who || !speed || ((flags & kGoRoute) != 0 ? count != 0 || w.size() != 6 : count == 0 || w.size() != 5 + count)) {
				return std::nullopt;
			}
			std::string text = "go " + *who;
			if ((flags & kGoRoute) != 0) {
				text += " along 0x" + hex(w[5], 8);
			} else {
				text += " to [";
				for (std::size_t i = 5; i < w.size(); ++i) {
					text += (i == 5 ? "(" : " (") + std::to_string(w[i] >> kCellShift) + ", " + std::to_string(w[i] & ((1u << kCellShift) - 1)) + ")";
				}
				text += "]";
			}
			return text + " speed " + *speed + ((flags & kGoNear) != 0 ? " near" : "") + ((flags & kGoPut) != 0 ? " put" : "") + (rest != 0 ? " bits 0x" + hex(rest, 8) : "");
		}
		case kFire: {
			if (w.size() != 10 || (w[1] >> 16) != 0) {
				return std::nullopt;
			}
			const auto weapon = symbolName((w[0] >> 16) & 0xFF);
			std::array<std::optional<std::string>, 7> f{shortest(w[2]), shortest(w[4]), shortest(w[5]), shortest(w[6]), shortest(w[7]), shortest(w[8]), shortest(w[9])};
			if (!weapon || std::ranges::any_of(f, [](const auto &x) { return !x.has_value(); }) || ((w[0] & kFirePlus) == 0 && (w[4] != 0 || w[5] != 0 || w[6] != 0))) {
				return std::nullopt;
			}
			std::string text = "fire " + *weapon + " from object " + std::to_string(w[1] & 0xFF);
			if (((w[1] >> 8) & 0xFF) != 0) {
				text += " at object " + std::to_string((w[1] >> 8) & 0xFF);
			}
			text += " toward (" + *f[4] + ", " + *f[5] + ", " + *f[6] + ") value " + *f[0];
			if ((w[0] & kFirePlus) != 0) {
				text += " plus (" + *f[1] + ", " + *f[2] + ", " + *f[3] + ")";
			}
			if ((w[0] & kFireAroundSelf) != 0) {
				text += " around self";
			}
			if (const std::uint32_t rest = w[0] & ~(0x00FF0000u | kFirePlus | kFireAroundSelf); rest != 0) {
				text += " bits 0x" + hex(rest, 8);
			}
			return text + (w[3] != 0 ? with(std::span(w).subspan(3, 1)) : "");
		}
		case kMove: {
			std::array<std::optional<std::string>, 4> f{shortest(w.size() == 10 ? w[1] : 0), shortest(w.size() == 10 ? w[2] : 0), shortest(w.size() == 10 ? w[3] : 0),
														shortest(w.size() == 10 ? w[7] : 0)};
			if (w.size() != 10 || (w[9] & 0xF) != kMoveWay || std::ranges::any_of(f, [](const auto &x) { return !x.has_value(); })) {
				return std::nullopt;
			}
			std::string text = "move character " + std::to_string(w[0]) + " to (" + *f[0] + ", " + *f[1] + ", " + *f[2] + ") of " + (w[8] == kOwnTarget ? std::string("this") : "object " + std::to_string(w[8])) +
							   " short " + *f[3] + ((w[9] & kMoveLevel) != 0 ? " level" : "");
			if (const std::uint32_t rest = w[9] & ~(0xFu | kMoveLevel); rest != 0) {
				text += " bits 0x" + hex(rest, 8);
			}
			return text + (w[4] != 0 || w[5] != 0 || w[6] != 0 ? with(std::span(w).subspan(4, 3)) : "");
		}
		case kAnimation: {
			if (w.size() != 4 || w[3] != 0xFFFFFFFF) {
				return std::nullopt;
			}
			const auto who = w[2] == kSelf ? std::optional("character " + std::to_string(w[0])) : w[0] == 0 ? target(w[2], w[3]) : std::nullopt;
			const auto stance = (w[1] >> 16) == 0 ? symbolName(w[1]) : std::nullopt;
			return who ? std::optional((stance ? "set stance " + *stance : "set animation " + std::to_string(w[1])) + " of " + *who) : std::nullopt;
		}
		case kEvent: {
			if (w.size() != 8) {
				return std::nullopt;
			}
			const std::uint32_t flags = w[7];
			std::array<std::optional<std::string>, 5> f{shortest(w[1]), shortest(w[2]), shortest(w[3]), shortest(w[4]), shortest(w[5])};
			if (std::ranges::any_of(f, [](const auto &x) { return !x.has_value(); }) || ((flags & kEventReach) == 0 && w[4] != 0) || ((flags & kEventLong) == 0 && w[5] != 0) ||
				((flags & kEventOfObject) == 0 && w[6] != 0)) {
				return std::nullopt;
			}
			std::string text = "event " + std::to_string(flags & 0x7FFF) + " at (" + *f[0] + ", " + *f[1] + ", " + *f[2] + ")";
			if ((flags & kEventOfObject) != 0) {
				text += " of " + (w[6] == kOwnTarget ? std::string("this") : "object " + std::to_string(w[6]));
			}
			if ((flags & kEventReach) != 0) {
				text += " reach " + *f[3];
			}
			if ((flags & kEventLong) != 0) {
				text += " for " + *f[4] + "s";
			}
			if (const std::uint32_t rest = flags & ~(0x7FFFu | kEventReach | kEventLong | kEventOfObject); rest != 0) {
				text += " bits 0x" + hex(rest, 8);
			}
			return text + (w[0] != 0 ? " by character " + std::to_string(w[0]) : "");
		}
		case kSay: {
			const std::uint32_t twice = (w[1] >> 8) & 0xFF;
			// The lines end with a half word of zero.
			const std::size_t count = twice / 2;
			if (w.size() < 6 || w[0] != 0 || w[2] != 0 || (w[1] >> 24) != 0 || ((w[1] >> 16) & 0xFF) != twice || twice % 2 != 0 || twice == 0 || w.size() != 5 + count / 2 + 1 ||
				((w[5 + count / 2] >> (16 * (count % 2))) != 0)) {
				return std::nullopt;
			}
			const auto who = target(w[3], w[4]);
			std::string lines = "[";
			for (std::size_t i = 0; i < twice / 2; ++i) {
				const auto line = symbolName((w[5 + i / 2] >> (16 * (i % 2))) & 0xFFFF);
				if (!line) {
					return std::nullopt;
				}
				lines += (i == 0 ? "" : " ") + *line;
			}
			if (!who) {
				return std::nullopt;
			}
			const std::uint32_t flags = w[1] & 0xFF, rest = flags & ~(kSayWaits | kSayAnyhow | kSayUsual);
			return "say " + lines + "] by " + *who + ((flags & kSayWaits) != 0 ? " and wait" : "") + ((flags & kSayAnyhow) != 0 ? " anyhow" : "") +
				   ((flags & kSayUsual) == 0 ? " unusual" : "") + (rest != 0 ? " bits 0x" + hex(rest, 2) : "");
		}
		case kState: {
			if (w.size() < 4 || w[0] != 0) {
				return std::nullopt;
			}
			const auto who = w[2] == 0 && w[3] == 0 ? std::optional(std::string("nobody")) : target(w[2], w[3]);
			if (!who) {
				return std::nullopt;
			}
			const bool more = std::any_of(w.begin() + 4, w.end(), [](std::uint32_t x) { return x != 0; });
			return "set state 0x" + hex(w[1], 8) + " of " + *who + (more ? with(std::span(w).subspan(4)) : " zeros " + std::to_string(w.size() - 4));
		}
		case kInRegion: {
			const auto who = w.size() == 8 && w[0] == 0 && w[1] == 0 && w[2] == 0 && w[4] == 0 && w[7] == kRegionTail ? target(w[5], w[6]) : std::nullopt;
			return who ? std::optional(*who + " in region 0x" + hex(w[3], 8)) : std::nullopt;
		}
		case kInState: {
			const auto who = w.size() == 4 && w[0] == 0 ? target(w[2], w[3]) : std::nullopt;
			return who ? std::optional(*who + " in state 0x" + hex(w[1], 2)) : std::nullopt;
		}
		case kInView: {
			const auto viewer = w.size() == 7 && w[0] == 0 && w[1] == 0 && w[2] == 0 ? target(w[3], w[4]) : std::nullopt, seen = viewer ? target(w[5], w[6]) : std::nullopt;
			return seen ? std::optional(*viewer + " sees " + *seen) : std::nullopt;
		}
		default: return std::nullopt;
		}
	}

	// The words of a command whose words are of a form the spec knows, or nothing.
	std::optional<std::string> words(const Command &command) const {
		const auto &w = command.words;
		const bool plain = command.flags == kStructure && !command.conditions;
		if (command.number == kAnimate && command.flags == 1 && !command.conditions && w.size() >= 12 && w[0] == 0 && w[1] == 0 && w[2] == 0 && w[4] == 0 && w[5] == 0 && w[6] == 0 &&
			w[10] == 0 && (w[7] & 0xFF) == w.size() - 11) {
			const auto who = target(w[8], w[9]);
			const auto seconds = shortest(w[3]);
			if (!who || !seconds) {
				return std::nullopt;
			}
			std::string text = "animate " + *who + " with [";
			for (std::size_t i = 11; i < w.size(); ++i) {
				text += (i == 11 ? "" : " ") + name(w[i]);
			}
			text += "] for " + *seconds + "s";
			return text + ((w[7] & ~0xFFu) != kAnimateUsual ? " bits 0x" + hex(w[7] & ~0xFFu, 8) : "");
		}
		if (const auto turned = rotated(command)) {
			return turned;
		}
		if (const auto ai = aiWords(command)) {
			return ai;
		}
		switch (command.number) {
		case kFalse: return plain && w.empty() ? std::optional(std::string("false")) : std::nullopt;
		case kBlur: return plain && w.size() == 7 && std::ranges::all_of(w, [](std::uint32_t x) { return x == 0; }) ? std::optional(std::string("blur")) : std::nullopt;
		case kFade: {
			if (command.flags != 0 || command.conditions || w.size() != 5 || (w[0] >> 16) != 0) {
				return std::nullopt;
			}
			const std::array f{shortest(w[1]), shortest(w[2]), shortest(w[3]), shortest(w[4])};
			if (std::ranges::any_of(f, [](const auto &x) { return !x.has_value(); })) {
				return std::nullopt;
			}
			return "fade " + (w[0] == kFadeOwn ? std::string("this") : "object " + std::to_string(w[0])) + " from " + *f[0] + " to " + *f[1] + " for " + *f[3] + "s by " + *f[2];
		}
		case kTracks: {
			if (command.flags != 0 || command.conditions || w.empty() || w.size() != 1 + kPartWords * w[0]) {
				return std::nullopt;
			}
			std::string text = "follow tracks [";
			for (std::size_t part = 0; part < w[0]; ++part) {
				const auto first = w.begin() + static_cast<std::ptrdiff_t>(1 + kPartWords * part);
				if (first[0] != kPart || (first[1] & 0xFF) != 0 || std::any_of(first + 2, first + static_cast<std::ptrdiff_t>(kPartWords), [](std::uint32_t x) { return x != 0; })) {
					return std::nullopt;
				}
				text += (part == 0 ? "(" : ", (") + std::to_string(first[1] >> 16) + ", " + objectText((first[1] >> 8) & 0xFF) + ")";
			}
			return text + "]";
		}
		case kAsk: {
			const auto named = plain && !w.empty() ? symbolName(w[0]) : std::nullopt;
			return named ? std::optional("ask " + *named + (w.size() > 1 ? with(std::span(w).subspan(1)) : "")) : std::nullopt;
		}
		case kTimer: {
			const auto seconds = plain && w.size() == 4 && w[2] == w[3] ? shortest(w[2]) : std::nullopt;
			return seconds ? std::optional("timer " + std::to_string(w[1]) + " for " + *seconds + "s" + (w[0] != 0 ? with(std::span(w).first(1)) : "")) : std::nullopt;
		}
		case kAlign:
			return command.flags == 0 && !command.conditions && std::ranges::all_of(w, [](std::uint32_t x) { return x == 0; }) ? std::optional("align " + std::to_string(w.size()))
																											   : std::nullopt;
		case kBreak: return plain && w.empty() ? std::optional(std::string("break")) : std::nullopt;
		case kLoop:
			if (!plain || w.size() != 2 || w[0] != 1) {
				return std::nullopt;
			}
			return w[1] == 0xFFFFFFFF ? std::string("loop forever") : "loop " + std::to_string(w[1]) + " times";
		case kMark: {
			if (!plain || w.size() != kMarkName + 1 || w[kMarkName] > 1) {
				return std::nullopt;
			}
			const auto mark = textFrom(std::vector<std::uint32_t>(w.begin(), w.begin() + kMarkName), 0);
			return mark ? std::optional(std::string(w[kMarkName] == 1 ? "hide mark \"" : "show mark \"") + mark->first + "\"" + (mark->second != 0 ? " room " + std::to_string(mark->second) : ""))
						: std::nullopt;
		}
		case kMessage: {
			if (!plain || w.size() <= kMessageKey || std::any_of(w.begin() + 5, w.begin() + kMessageKey, [](std::uint32_t x) { return x != 0; })) {
				return std::nullopt;
			}
			const auto key = textFrom(w, kMessageKey);
			const auto seconds = shortest(w[4]);
			if (!key || !seconds) {
				return std::nullopt;
			}
			return "message \"" + key->first + "\" " + (w[0] == 0 ? std::string("at top") : w[0] == 1 ? std::string("at bottom") : "in box " + std::to_string(w[0])) + " for " + *seconds + "s" +
				   (key->second != 0 ? " room " + std::to_string(key->second) : "") +
				   (w[1] != 0 || w[2] != 0 || w[3] != 0 ? " with [0x" + hex(w[1], 8) + " 0x" + hex(w[2], 8) + " 0x" + hex(w[3], 8) + "]" : "");
		}
		case kSound: {
			// sound NAME [at this | at object N] [at (X, Y, Z)] [at effect] [bits B], or stop sound NAME ...
			if (!plain || w.size() != 8 || w[2] != 0 || w[3] != 0 || ((w[0] & kSoundBegins) != 0) == ((w[0] & kSoundEnds) != 0) || ((w[0] & kAtObject) == 0 && w[4] != 0) ||
				((w[0] & kAtPlace) == 0 && (w[5] != 0 || w[6] != 0 || w[7] != 0)) || w[4] > 0xFF) {
				return std::nullopt;
			}
			const auto named = symbolName(w[1]);
			const auto x = shortest(w[5]), y = shortest(w[6]), z = shortest(w[7]);
			if (!named || ((w[0] & kAtPlace) != 0 && (!x || !y || !z))) {
				return std::nullopt;
			}
			std::string text = std::string((w[0] & kSoundEnds) != 0 ? "stop sound " : "sound ") + *named;
			if ((w[0] & kAtObject) != 0) {
				text += w[4] == kOwnObject ? " at this" : " at object 0x" + hex(w[4], 2);
			}
			if ((w[0] & kAtPlace) != 0) {
				text += " at (" + *x + ", " + *y + ", " + *z + ")";
			}
			if ((w[0] & kAtEffect) != 0) {
				text += " at effect";
			}
			if (const std::uint32_t rest = w[0] & ~(kSoundBegins | kSoundEnds | kAtObject | kAtPlace | kAtEffect); rest != 0) {
				text += " bits 0x" + hex(rest, 8);
			}
			return text;
		}
		case kValve: {
			if (!plain || w.size() != 3 || (w[2] >> 16) != 0) {
				return std::nullopt;
			}
			const std::uint32_t how = w[2] & 0xFF, from = (w[2] >> 8) & 0xFF;
			const auto variable = symbolName(w[0]);
			const auto compare = wordOf(kCompares, how), change = wordOf(kChanges, how);
			const auto value = from == kVariable ? symbolName(w[1]) : from == kNumber || from == kOwn ? std::optional(std::to_string(w[1])) : std::nullopt;
			if (!variable || !value || (!compare && !change)) {
				return std::nullopt;
			}
			return std::string(change ? "set " : "") + (from == kOwn ? "own " : "") + *variable + " " + std::string(compare ? *compare : *change) + " " + *value;
		}
		case kWait: {
			if (command.flags != 0 || command.conditions || w.empty()) {
				return std::nullopt;
			}
			if (w.size() == 2 && (w[0] == kSeconds || w[0] == kSecondsToo)) {
				const auto seconds = shortest(w[1]);
				return seconds ? std::optional("wait " + *seconds + "s" + (w[0] == kSecondsToo ? " form 10" : "")) : std::nullopt;
			}
			if (w.size() == 2 && w[0] == kFrames && w[1] <= 0x7FFFFFFF) {
				return "wait " + std::to_string(w[1]) + "f";
			}
			if (w.size() == 4 && w[0] == kSecondsMore) {
				const auto least = shortest(w[2]), more = shortest(w[3]);
				return least && more ? std::optional("wait " + *least + "s plus up to " + *more + "s" + (w[1] != 0 ? " copy 0x" + hex(w[1], 8) : "")) : std::nullopt;
			}
			return std::nullopt;
		}
		case kChance: {
			const auto weight = plain && w.size() == 1 ? shortest(w[0]) : std::nullopt;
			return weight ? std::optional("chance " + *weight) : std::nullopt;
		}
		case kExpression: {
			if (plain && w.size() == 1 && (w[0] == kOpen || w[0] == kClose)) {
				return std::string(w[0] == kOpen ? "begin" : "end");
			}
			const auto join = plain && w.size() == 1 ? wordOf(kJoins, w[0]) : std::nullopt;
			return join ? std::optional(std::string(*join)) : std::nullopt;
		}
		case kObjectState: {
			if (!plain || w.size() != 1 || (w[0] >> 24) != 0 || (w[0] & 0xFFFF) > 1) {
				return std::nullopt;
			}
			const std::uint32_t object = (w[0] >> 16) & 0xFF;
			const auto named = object == kItself ? std::optional(std::string(kThis)) : objectNamed(objects_, w[0] & 0xFFFF0000).transform([&](std::uint32_t h) { return name(h); });
			return named ? std::optional(std::string((w[0] & 0xFFFF) == 1 ? "show " : "hide ") + *named) : std::nullopt;
		}
		case kCallSequence:
		case kStopSequence:
		case kStopScript: {
			const auto named = plain && w.size() == 1 ? symbolName(w[0]) : std::nullopt;
			return named ? std::optional(std::string(command.number == kCallSequence ? "call sequence " : command.number == kStopSequence ? "stop sequence " : "stop ") + *named)
						 : std::nullopt;
		}
		case kCallScript: {
			const auto named = plain && w.size() == 4 ? symbolName(w[0] >> 24) : std::nullopt;
			if (!named) {
				return std::nullopt;
			}
			const std::uint32_t rest = w[0] & 0xFFFFFF & ~kCallWaits;
			std::string text = "call " + *named + ((w[0] & kCallWaits) != 0 ? " and wait" : "") + (rest != 0 ? " bits 0x" + hex(rest, 6) : "");
			if (w[1] != 0 || w[2] != 0 || w[3] != 0) {
				text += " with [0x" + hex(w[1], 8) + " 0x" + hex(w[2], 8) + " 0x" + hex(w[3], 8) + "]";
			}
			return text;
		}
		default: return placed(command);
		}
	}

	// place player at (x, y, z), turn player to (x, y, z), with form 2 where the low half is 2.
	std::optional<std::string> placed(const Command &command) const {
		if ((command.number != kPlace && command.number != kTurn) || command.flags != kStructure || command.words.size() != 4 || command.conditions) {
			return std::nullopt;
		}
		const std::uint32_t form = command.words[0] & 0xFFFF;
		const auto object = objectNamed(objects_, command.words[0]);
		const auto x = shortest(command.words[1]), y = shortest(command.words[2]), z = shortest(command.words[3]);
		if (!x || !y || !z) {
			return std::nullopt;
		}
		// An object of the script by its symbol, else by the high half as it is, whose meaning beyond the objects is not known.
		const std::string who = object ? name(*object) : "object 0x" + hex(command.words[0] >> 16, 4);
		return std::string(command.number == kPlace ? "place " : "turn ") + who + (command.number == kPlace ? " at (" : " to (") + *x + ", " + *y + ", " + *z + ")" +
			   (form != 1 ? " form " + std::to_string(form) : "");
	}

	static std::string op(const Command &command) {
		std::string text = "op 0x" + hex(command.number, 2) + " flags " + std::to_string(command.flags);
		if (!command.words.empty()) {
			text += " [";
			for (std::size_t i = 0; i < command.words.size(); ++i) {
				text += (i > 0 ? " 0x" : "0x") + hex(command.words[i], 8);
			}
			text += "]";
		}
		return text;
	}

	void conditions(int depth, const Command &command) {
		std::size_t at = 0;
		commands(depth, *command.conditions, at, command.conditions->size());
	}

	// The commands from at to end; IF to ENDIF and WHILE to END_WHILE become blocks. at is left after what was written.
	void commands(int depth, const std::vector<Command> &all, std::size_t &at, std::size_t end) {
		while (at < end) {
			const Command &command = all[at];
			const std::uint16_t kind = command.number & 0xFF;
			if (kind == kIf && command.conditions && plain(command)) {
				// if { conditions } then { ... } elseif { ... } then { ... } else { ... }
				std::string opening = "if {";
				Command current = command;
				++at;
				line(depth, opening);
				conditions(depth + 1, current);
				while (true) {
					line(depth, "} then {");
					commands(depth + 1, all, at, end);
					if (at >= end) {
						return;  // not reached on the disc: IFs nest
					}
					const Command &next = all[at];
					const std::uint16_t nextKind = next.number & 0xFF;
					++at;
					if (nextKind == kElseIf) {
						line(depth, "} elseif {");
						conditions(depth + 1, next);
					} else if (nextKind == kElse) {
						line(depth, "} else {");
						commands(depth + 1, all, at, end);
						++at;
						line(depth, "}");
						return commands(depth, all, at, end);
					} else {
						line(depth, "}");
						return commands(depth, all, at, end);
					}
				}
			}
			if (kind == kWhile && plain(command)) {
				++at;
				if (command.conditions) {
					line(depth, "while {");
					conditions(depth + 1, command);
					line(depth, "} then {");
				} else {
					line(depth, "while then {");
				}
				commands(depth + 1, all, at, end);
				++at;
				line(depth, "}");
				continue;
			}
			if (kind == kElseIf || kind == kElse || kind == kEndIf || kind == kEndWhile) {
				return;  // ends the body of who called
			}
			if (command.conditions) {
				// wait until every 10f { conditions }: how often it looks, in the second byte of its first word.
				const auto &w = command.words;
				const bool until = command.number == kWaitUntil && command.flags == kStructure && w.size() == 2 && (w[0] & 0xFFFF00FF) == 0 && w[1] == 0;
				line(depth, (until ? "wait until every " + std::to_string((w[0] >> 8) & 0xFF) + "f" : op(command)) + " {");
				conditions(depth + 1, command);
				line(depth, "}");
			} else if (const auto lit = light(command)) {
				line(depth, "light {");
				std::string fixed = "words [";
				for (std::size_t i = 0; i < lit->words.size(); ++i) {
					fixed += (i == 0 ? "0x" : i % 8 == 0 ? "\n" + std::string(static_cast<std::size_t>(depth + 2), '\t') + "0x" : " 0x") + hex(lit->words[i], 8);
				}
				line(depth + 1, fixed + "]");
				for (const auto &[what, list] : {std::pair{"reach", &lit->reach}, std::pair{"colors", &lit->colors}}) {
					if (list->empty()) {
						continue;
					}
					std::string text = std::string(what) + " [";
					for (std::size_t i = 0; i < list->size(); ++i) {
						text += (i == 0 ? "(" : ", (");
						for (std::size_t k = 0; k < (*list)[i].size(); ++k) {
							text += (k == 0 ? "" : ", ") + (*list)[i][k];
						}
						text += ")";
					}
					line(depth + 1, text + "]");
				}
				line(depth, "}");
			} else if (const auto parts = particles(command)) {
				line(depth, "particles {");
				std::string fixed = "words [";
				for (std::size_t i = 0; i < parts->words.size(); ++i) {
					fixed += (i == 0 ? "0x" : i % 8 == 0 ? "\n" + std::string(static_cast<std::size_t>(depth + 2), '\t') + "0x" : " 0x") + hex(parts->words[i], 8);
				}
				line(depth + 1, fixed + "]");
				for (const auto &[what, list] : {std::pair{"colors", &parts->colors}, std::pair{"sizes", &parts->sizes}}) {
					if (list->empty()) {
						continue;
					}
					std::string text = std::string(what) + " [";
					for (std::size_t i = 0; i < list->size(); ++i) {
						text += (i == 0 ? "(" : ", (");
						for (std::size_t k = 0; k < (*list)[i].size(); ++k) {
							text += (k == 0 ? "" : ", ") + (*list)[i][k];
						}
						text += ")";
					}
					line(depth + 1, text + "]");
				}
				line(depth, "}");
			} else {
				line(depth, words(command).value_or(op(command)));
			}
			++at;
		}
	}

	// A structural command as the disc has them all: one word, and flags 2. Others are op lines.
	static bool plain(const Command &command) { return command.words.size() == 1 && command.flags == kStructure; }

	const Zanm &zanm_;
	const std::map<std::uint32_t, std::string> &known_;
	std::vector<std::optional<std::uint32_t>> objects_;
	std::vector<std::uint32_t> own_;  // the symbols of the script
	std::string out_;
};

// Reading source back.
class Reader {
public:
	Reader(const Mission &mission, Messages &messages) : mission_(mission), messages_(messages) {}

	std::optional<Zanm> run(const Zanm &base) {
		Zanm out = base;
		std::size_t scripts = 0;
		bool listed = false;
		for (const Form &form : mission_.forms) {
			const auto &items = form.items;
			if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names")) {
				continue;
			}
			if (items[0].is("symbols") && items.size() == 2 && items[1].kind == Item::Kind::List) {
				out.symbols = hashes(items[1]);
				listed = true;
				continue;
			}
			// script NAME like @M { ... }: a new script after the base's, with the record and lists of the base's @M and its own name.
			if (items[0].is("script") && items.size() == 5 && (items[1].kind == Item::Kind::Word || items[1].kind == Item::Kind::Hash) && items[2].is("like") &&
				items[3].kind == Item::Kind::Record && items[4].kind == Item::Kind::Block) {
				if (scripts != base.scripts.size() || items[3].number >= base.scripts.size()) {
					messages_.error(items[0].place, "a new script comes after all of the base's, like one of them");
					return std::nullopt;
				}
				Script made = base.scripts[items[3].number];
				script(items[4], out, made);
				const std::uint32_t name = hash(items[1]);
				const auto own = std::ranges::find_if(made.symbols, [&](std::uint16_t number) { return number < out.symbols.size() && out.symbols[number] == name; });
				const auto index = own - made.symbols.begin();
				if (own == made.symbols.end() || index > 0xFF || made.record.empty()) {
					messages_.error(items[1].place, "a new script's name is one of its symbols, among the first 256");
					continue;
				}
				// The low byte of its first word says which of its symbols is its name (docs/re/story.md).
				made.record[0] = static_cast<std::byte>(index);
				out.scripts.push_back(std::move(made));
				continue;
			}
			if (items[0].is("script") && items.size() == 3 && items[1].kind == Item::Kind::Record && items[2].kind == Item::Kind::Block) {
				if (items[1].number != scripts || scripts >= base.scripts.size()) {
					messages_.error(items[1].place, "scripts are in the order of the base's, and as many: this one is @" + std::to_string(scripts));
					return std::nullopt;
				}
				script(items[2], out, out.scripts[scripts]);
				++scripts;
				continue;
			}
			messages_.error(form.place, "not a part of a source of scripts");
		}
		// Calls and stops that the base's script did not make get their links, so that the game knows them; those it made stay as they
		// are, also the few without a link on the disc.
		for (std::size_t i = 0; i < out.scripts.size(); ++i) {
			const auto before = i < base.scripts.size() ? namedScripts(base.scripts[i]) : std::set<std::uint32_t>{};
			std::set<std::uint32_t> added;
			for (const std::uint32_t symbol : namedScripts(out.scripts[i])) {
				if (!before.contains(symbol)) {
					added.insert(symbol);
				}
			}
			if (const auto wrong = added.empty() ? std::nullopt : link(out.scripts[i], added)) {
				messages_.error({}, "script @" + std::to_string(i) + ": " + *wrong);
			}
		}
		if (!listed || scripts != base.scripts.size()) {
			messages_.error({}, "a source of scripts has the entry's symbols and all its scripts");
		}
		// What follows the symbols keeps its place in 16 bytes, as the keys of tracks are there on the disc (docs/re/scenes.md): a list
		// that grows by other than four is filled up with symbols that nothing names.
		for (std::uint32_t filler = 0; out.listed && (out.symbols.size() - base.symbols.size()) % 4 != 0; ++filler) {
			const std::uint32_t hash = formats::nameHash("filler " + std::to_string(filler));
			if (!std::ranges::contains(out.symbols, hash)) {
				out.symbols.push_back(hash);
			}
		}
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	std::uint32_t hash(const Item &item) {
		if (item.kind == Item::Kind::Hash) {
			return static_cast<std::uint32_t>(item.number);
		}
		if (item.is(kPlayer) || item.is(kThis)) {
			return formats::nameHash(item.text);
		}
		if (item.kind == Item::Kind::Word) {
			if (const auto found = mission_.names.byText.find(item.text); found != mission_.names.byText.end()) {
				return found->second.hash;
			}
		}
		messages_.error(item.place, "a symbol: a name, or a hash as #7A3F1C22");
		return 0;
	}

	std::vector<std::uint32_t> hashes(const Item &list) {
		std::vector<std::uint32_t> out;
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				out.push_back(hash(item));
			}
		}
		return out;
	}

	std::optional<std::uint32_t> number(const Item &item, std::uint32_t most = 0xFFFFFFFF) {
		std::uint64_t value = 0;
		const std::string &text = item.text;
		const bool hexadecimal = text.starts_with("0x");
		const char *begin = text.data() + (hexadecimal ? 2 : 0), *end = text.data() + text.size();
		const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end || value > most) {
			messages_.error(item.place, "a whole number up to " + std::to_string(most) + ", as 12 or 0x1E");
			return std::nullopt;
		}
		return static_cast<std::uint32_t>(value);
	}

	void script(const Item &block, const Zanm &zanm, Script &script) {
		std::map<std::uint32_t, std::uint16_t> entryNumber;
		for (std::size_t i = 0; i < zanm.symbols.size(); ++i) {
			entryNumber.emplace(zanm.symbols[i], static_cast<std::uint16_t>(i));
		}
		std::vector<std::uint32_t> own;
		const std::size_t symbolCount = script.symbols.size();
		objects_.clear();
		script.blocks.clear();
		for (const Form &form : block.forms) {
			const auto &items = form.items;
			if (!items.empty() && items[0].is("symbols") && items.size() == 2 && items[1].kind == Item::Kind::List) {
				own = hashes(items[1]);
				script.symbols.clear();
				for (std::size_t i = 0; i < own.size(); ++i) {
					const auto found = entryNumber.find(own[i]);
					if (found == entryNumber.end()) {
						messages_.error(items[1].place, "a symbol of a script is in the entry's list");
						return;
					}
					script.symbols.push_back(found->second);
				}
				// Its lists follow its symbols: with more or fewer, they move along, byte for byte.
				if (own.size() != symbolCount && !relay(script, symbolCount, nullptr)) {
					messages_.error(items[1].place, "the lists of this script are not of the disc's form, so its symbols cannot change");
				}
				objects_ = objectsOf(script, own.size(), own);
				own_ = own;
				continue;
			}
			if (items.size() == 5 && items[0].is("sequence") && items[2].is("mode") && items[4].kind == Item::Kind::Block) {
				const std::uint32_t called = hash(items[1]);
				const auto place = std::ranges::find(own, called);
				const auto mode = number(items[3]);
				if (place == own.end()) {
					messages_.error(items[1].place, "a sequence is named by a symbol of its script");
					continue;
				}
				Block one;
				one.head[0] = static_cast<std::uint32_t>(place - own.begin());
				one.head[1] = mode.value_or(0);
				one.commands = commands(items[4].forms);
				script.blocks.push_back(std::move(one));
				continue;
			}
			messages_.error(form.place, "a script has its symbols and sequences");
		}
	}

	std::vector<Command> commands(const std::vector<Form> &forms) {
		std::vector<Command> out;
		for (const Form &form : forms) {
			statement(form, out);
		}
		return out;
	}

	// op 0x11 flags 1 [0x00000010] { conditions }
	void op(const std::vector<Item> &items, std::vector<Command> &out) {
		if (items.size() < 4 || !items[2].is("flags")) {
			messages_.error(items[0].place, "op NUMBER flags FLAGS [WORDS] { CONDITIONS }");
			return;
		}
		const auto number = this->number(items[1], 0xFFFF);
		const auto flags = this->number(items[3], 15);
		Command command{static_cast<std::uint16_t>(number.value_or(0)), static_cast<std::uint8_t>(flags.value_or(0)), {}, std::nullopt};
		std::size_t at = 4;
		if (at < items.size() && items[at].kind == Item::Kind::List) {
			for (const auto &element : items[at].elements) {
				for (const Item &word : element) {
					command.words.push_back(this->number(word).value_or(0));
				}
			}
			++at;
		}
		if (at < items.size() && items[at].kind == Item::Kind::Block) {
			if (!conditionsAt(command.number) || 4 + 4 * command.words.size() != *conditionsAt(command.number)) {
				messages_.error(items[at].place, "only IF, ELSEIF, WHILE and WAIT_UNTIL hold conditions, after their words");
			}
			command.conditions = commands(items[at].forms);
			++at;
		}
		if (at != items.size()) {
			messages_.error(items[at].place, "more than an op has");
		}
		out.push_back(std::move(command));
	}

	std::optional<std::uint32_t> real(const Item &item) {
		float value = 0;
		const char *begin = item.text.data(), *end = item.text.data() + item.text.size();
		const auto [stop, error] = std::from_chars(begin, end, value);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end) {
			messages_.error(item.place, "a number, as 0.5 or -12");
			return std::nullopt;
		}
		return std::bit_cast<std::uint32_t>(value);
	}

	// The number among the script's symbols of one by its name.
	std::uint32_t symbolNumber(const Item &item) {
		const std::uint32_t wanted = hash(item);
		const auto found = std::ranges::find(own_, wanted);
		if (found == own_.end()) {
			messages_.error(item.place, "not a symbol of the script, after its symbols");
			return 0;
		}
		return static_cast<std::uint32_t>(found - own_.begin());
	}

	// 10f as 10, for reading it as a number.
	static Item withoutUnit(Item item, std::size_t unit) {
		item.text.resize(item.text.size() - std::min(unit, item.text.size()));
		return item;
	}

	std::optional<std::uint32_t> seconds(const Item &item, std::string_view unit) {
		float value = 0;
		const bool fits = item.kind == Item::Kind::Number && item.text.ends_with(unit);
		const char *begin = item.text.data(), *end = item.text.data() + item.text.size() - (fits ? unit.size() : 0);
		const auto [stop, error] = std::from_chars(begin, end, value);
		if (!fits || error != std::errc{} || stop != end) {
			messages_.error(item.place, "a number of seconds, as 1.5s");
			return std::nullopt;
		}
		return std::bit_cast<std::uint32_t>(value);
	}

	// set [own] NAME = VALUE, and NAME == VALUE as a condition; VALUE a number or another variable of the script.
	void valve(const std::vector<Item> &items, std::vector<Command> &out) {
		const bool change = items[0].is("set");
		std::size_t at = change ? 1 : 0;
		const bool own = at < items.size() && items[at].is("own");
		at += own ? 1 : 0;
		const auto how = at + 3 == items.size() ? (change ? valueOf(kChanges, items[at + 1].text) : valueOf(kCompares, items[at + 1].text)) : std::nullopt;
		if (!how || !(items[at + 1].kind == Item::Kind::Symbol || items[at + 1].is("has"))) {
			messages_.error(items[0].place, change ? "set NAME = VALUE, or += -= *= |=" : "a condition: NAME == VALUE, or != > < >= <= has");
			return;
		}
		const std::uint32_t variable = symbolNumber(items[at]);
		const Item &value = items[at + 2];
		const bool other = value.kind == Item::Kind::Word || value.kind == Item::Kind::Hash;
		if (own && other) {
			messages_.error(value.place, "own NAME takes a number");
		}
		const std::uint32_t word = other ? symbolNumber(value) : number(value).value_or(0);
		out.push_back({kValve, kStructure, {variable, word, *how | (own ? kOwn : other ? kVariable : kNumber) << 8}, std::nullopt});
	}

	// wait 1.5s [form 10], wait 10f, wait 2s plus up to 3s [copy WORD]
	void wait(const std::vector<Item> &items, std::vector<Command> &out) {
		if (items.size() == 2 && items[1].kind == Item::Kind::Number && items[1].text.ends_with("f")) {
			const auto frames = number(withoutUnit(items[1], 1), 0x7FFFFFFF);
			out.push_back({kWait, 0, {kFrames, frames.value_or(0)}, std::nullopt});
			return;
		}
		if (items.size() == 2 || (items.size() == 4 && items[2].is("form") && items[3].text == "10")) {
			out.push_back({kWait, 0, {items.size() == 4 ? kSecondsToo : kSeconds, seconds(items[1], "s").value_or(0)}, std::nullopt});
			return;
		}
		if ((items.size() == 6 || items.size() == 8) && items[2].is("plus") && items[3].is("up") && items[4].is("to") && items[5].kind == Item::Kind::Number &&
			(items.size() == 6 || items[6].is("copy"))) {
			const auto least = seconds(items[1], "s"), more = seconds(items[5], "s");
			out.push_back({kWait, 0, {kSecondsMore, items.size() == 8 ? number(items[7]).value_or(0) : 0, least.value_or(0), more.value_or(0)}, std::nullopt});
			return;
		}
		messages_.error(items[0].place, "wait 1.5s, wait 10f, wait 2s plus up to 3s, or wait until every 10f { CONDITIONS }");
	}

	// call NAME [and wait] [bits B] [with [W W W]], call sequence NAME
	void call(const std::vector<Item> &items, std::vector<Command> &out) {
		if (items.size() == 3 && items[1].is("sequence")) {
			out.push_back({kCallSequence, kStructure, {symbolNumber(items[2])}, std::nullopt});
			return;
		}
		std::size_t at = 2;
		std::uint32_t first = items.size() >= 2 ? symbolNumber(items[1]) << 24 : 0;
		std::array<std::uint32_t, 3> with{};
		if (at + 1 < items.size() && items[at].is("and") && items[at + 1].is("wait")) {
			first |= kCallWaits;
			at += 2;
		}
		if (at + 1 < items.size() && items[at].is("bits")) {
			first |= number(items[at + 1], 0xFFFFFF).value_or(0) & ~kCallWaits;
			at += 2;
		}
		if (at + 1 < items.size() && items[at].is("with") && items[at + 1].kind == Item::Kind::List && items[at + 1].elements.size() == 1 && items[at + 1].elements[0].size() == 3) {
			for (std::size_t i = 0; i < 3; ++i) {
				with[i] = number(items[at + 1].elements[0][i]).value_or(0);
			}
			at += 2;
		}
		if (items.size() < 2 || at != items.size()) {
			messages_.error(items[0].place, "call NAME, and then and wait, bits 0x000004, with [W W W] as it has them; or call sequence NAME");
			return;
		}
		out.push_back({kCallScript, kStructure, {first, with[0], with[1], with[2]}, std::nullopt});
	}

	// with [W ...] at the end of a line: its words, and the line without it.
	std::vector<std::uint32_t> withWords(const std::vector<Item> &items, std::size_t &end) {
		std::vector<std::uint32_t> out;
		if (end >= 2 && items[end - 2].is("with") && items[end - 1].kind == Item::Kind::List) {
			for (const auto &element : items[end - 1].elements) {
				for (const Item &item : element) {
					out.push_back(number(item).value_or(0));
				}
			}
			end -= 2;
		}
		return out;
	}

	// A target: a symbol of the script, or self.
	std::array<std::uint32_t, 2> target(const Item &item) {
		if (item.is("self")) {
			return {kSelf, kFound};
		}
		return {symbolNumber(item) << 16 | kBySymbol, kFound};
	}

	// A whole number, or a float with a point.
	std::uint32_t amount(const Item &item) {
		if (item.kind == Item::Kind::Number && item.text.contains('.')) {
			float value = 0;
			const auto [stop, error] = std::from_chars(item.text.data(), item.text.data() + item.text.size(), value);
			if (error != std::errc{} || stop != item.text.data() + item.text.size()) {
				messages_.error(item.place, "a number, as 4 or 0.5");
			}
			return std::bit_cast<std::uint32_t>(value);
		}
		return number(item).value_or(0);
	}

	// [set] param N of WHO OP VALUE, hold WHO, release WHO, WHO in region R, WHO in state S, WHO sees WHO; false if none of them.
	bool aiWorded(const std::vector<Item> &items, std::vector<Command> &out) {
		const bool change = items[0].is("set") && items.size() > 1 && items[1].is("param");
		const std::size_t at = change ? 1 : 0;
		if (items[at].is("param")) {
			const auto how = items.size() == at + 6 && items[at + 2].is("of") ? (change ? valueOf(kChanges, items[at + 4].text) : valueOf(kCompares, items[at + 4].text)) : std::nullopt;
			if (!how) {
				messages_.error(items[0].place, "param N of WHO == VALUE, or set param N of WHO = VALUE");
				return true;
			}
			const auto who = target(items[at + 3]);
			out.push_back({kParam, 0, {0, *how << 16 | number(items[at + 1], 0xFFFF).value_or(0), amount(items[at + 5]), who[0], who[1]}, std::nullopt});
			return true;
		}
		if ((items[0].is("hold") || items[0].is("release")) && (items.size() == 2 || (items.size() == 4 && items[2].is("words")))) {
			const auto who = target(items[1]);
			const std::uint32_t count = items.size() == 4 ? number(items[3], 64).value_or(kSignalWords) : kSignalWords;
			Command command{kSignal, 0, {0, items[0].is("hold") ? kHold : kRelease, who[0], who[1]}, std::nullopt};
			if (count < 4) {
				messages_.error(items[0].place, "words: 4 at least");
			}
			command.words.resize(std::max<std::size_t>(count, 4), 0);
			out.push_back(std::move(command));
			return true;
		}
		if (items.size() == 4 && items[1].is("in") && (items[2].is("region") || items[2].is("state"))) {
			const auto who = target(items[0]);
			if (items[2].is("region")) {
				out.push_back({kInRegion, 0, {0, 0, 0, number(items[3]).value_or(0), 0, who[0], who[1], kRegionTail}, std::nullopt});
			} else {
				out.push_back({kInState, 0, {0, number(items[3]).value_or(0), who[0], who[1]}, std::nullopt});
			}
			return true;
		}
		// go WHO to [(X, Z) ...] speed S [near] [put] [bits B], go WHO along ROUTE speed S ...
		if (items[0].is("go") && items.size() >= 6) {
			const auto who = target(items[1]);
			const bool route = items[2].is("along");
			std::vector<std::uint32_t> places;
			if (route) {
				places.push_back(number(items[3]).value_or(0));
			} else if (items[2].is("to") && items[3].kind == Item::Kind::List) {
				for (const auto &element : items[3].elements) {
					for (const Item &cell : element) {
						if (cell.kind != Item::Kind::Tuple || cell.elements.size() != 2 || cell.elements[0].size() != 1 || cell.elements[1].size() != 1) {
							messages_.error(cell.place, "a cell: (X, Z)");
							return true;
						}
						places.push_back(number(cell.elements[0][0], 0x7FFFF).value_or(0) << kCellShift | number(cell.elements[1][0], (1u << kCellShift) - 1).value_or(0));
					}
				}
			}
			if ((!route && (places.empty() || places.size() > 0xFF)) || !items[4].is("speed")) {
				messages_.error(items[0].place, "go WHO to [(X, Z), ...] speed S, or go WHO along ROUTE speed S");
				return true;
			}
			std::uint32_t flags = kGoUsual | (route ? kGoRoute : static_cast<std::uint32_t>(places.size()) << 2);
			for (std::size_t word = 6; word < items.size();) {
				if (items[word].is("near") || items[word].is("put")) {
					flags |= items[word].is("near") ? kGoNear : kGoPut;
					++word;
				} else if (word + 1 < items.size() && items[word].is("bits")) {
					flags |= number(items[word + 1]).value_or(0) & ~(kGoUsual | 0x3FCu | kGoNear | kGoPut | kGoRoute);
					word += 2;
				} else {
					messages_.error(items[word].place, "then near, put or bits B");
					return true;
				}
			}
			Command command{kGo, 0, {0, who[0], who[1], real(items[5]).value_or(0), flags}, std::nullopt};
			command.words.insert(command.words.end(), places.begin(), places.end());
			out.push_back(std::move(command));
			return true;
		}
		// animate WHO with [ACTIONS] for 0.65s [bits B]
		if (items[0].is("animate")) {
			if ((items.size() != 6 && items.size() != 8) || !items[2].is("with") || items[3].kind != Item::Kind::List || !items[4].is("for") || (items.size() == 8 && !items[6].is("bits"))) {
				messages_.error(items[0].place, "animate WHO with [ACTIONS] for 0.65s");
				return true;
			}
			const auto who = target(items[1]);
			std::vector<std::uint32_t> actions;
			for (const auto &element : items[3].elements) {
				for (const Item &item : element) {
					actions.push_back(hash(item));
				}
			}
			if (actions.empty() || actions.size() > 0xFF) {
				messages_.error(items[3].place, "1 to 255 actions");
				return true;
			}
			const std::uint32_t above = items.size() == 8 ? number(items[7]).value_or(0) & ~0xFFu : kAnimateUsual;
			Command command{kAnimate, 1, {0, 0, 0, seconds(items[5], "s").value_or(0), 0, 0, 0, above | static_cast<std::uint32_t>(actions.size()), who[0], who[1], 0}, std::nullopt};
			command.words.insert(command.words.end(), actions.begin(), actions.end());
			out.push_back(std::move(command));
			return true;
		}
		// message "KEY" at top|at bottom|in box N for 5s [room N]
		if (items[0].is("message")) {
			const bool box = items.size() >= 6 && items[2].is("in") && items[3].is("box");
			const std::size_t from = box ? 4 : 3;
			std::array<std::uint32_t, 3> with{};
			std::size_t end = items.size();
			if (end >= 2 && items[end - 2].is("with") && items[end - 1].kind == Item::Kind::List && items[end - 1].elements.size() == 1 && items[end - 1].elements[0].size() == 3) {
				for (std::size_t i = 0; i < 3; ++i) {
					with[i] = number(items[end - 1].elements[0][i]).value_or(0);
				}
				end -= 2;
			}
			if (end < from + 3 || items[1].kind != Item::Kind::Text || (!box && !(items[2].is("at") && (items[3].is("top") || items[3].is("bottom")))) || !items[from + 1].is("for") ||
				(end != from + 3 && !(end == from + 5 && items[from + 3].is("room")))) {
				messages_.error(items[0].place, "message \"KEY\" at top or at bottom, for 5s");
				return true;
			}
			const std::uint32_t where = box ? number(items[4]).value_or(0) : items[3].is("bottom") ? 1 : 0;
			Command command{kMessage, kStructure, {where, with[0], with[1], with[2], seconds(items[from + 2], "s").value_or(0), 0, 0, 0, 0, 0}, std::nullopt};
			std::vector<std::uint8_t> bytes(items[1].text.begin(), items[1].text.end());
			bytes.push_back(0);
			bytes.resize((bytes.size() + 3) / 4 * 4, 0);
			for (std::size_t i = 0; i < bytes.size(); i += 4) {
				std::uint32_t word = 0;
				for (std::size_t k = 0; k < 4; ++k) {
					word |= static_cast<std::uint32_t>(bytes[i + k]) << (8 * k);
				}
				command.words.push_back(word);
			}
			command.words.resize(command.words.size() + (end == from + 5 ? number(items[from + 4], 64).value_or(0) : 0), 0);
			out.push_back(std::move(command));
			return true;
		}
		// rotate WHAT from (X, Y, Z, W) to (X, Y, Z, W) in 0.2s relative|mode M
		if (items[0].is("rotate") && items.size() >= 8) {
			const bool other = items[1].is("object");
			const std::size_t from = other ? 3 : 2;
			const auto four = [&](const Item &item) {
				std::array<std::uint32_t, 4> values{};
				if (item.kind != Item::Kind::Tuple || item.elements.size() != 4) {
					messages_.error(item.place, "four numbers: (X, Y, Z, W)");
					return values;
				}
				for (std::size_t i = 0; i < 4; ++i) {
					values[i] = item.elements[i].size() == 1 ? real(item.elements[i][0]).value_or(0) : 0;
				}
				return values;
			};
			if (items.size() < from + 7 || !items[from].is("from") || !items[from + 2].is("to") || !items[from + 4].is("in") || (!items[1].is("this") && !other)) {
				messages_.error(items[0].place, "rotate this from (X, Y, Z, W) to (X, Y, Z, W) in 0.2s relative");
				return true;
			}
			const std::uint32_t what = other ? number(items[2], 0xFFFF).value_or(0) : kOwnTarget;
			const std::uint32_t how = items.size() == from + 7 && items[from + 6].is("relative") ? kRelative
									  : items.size() == from + 8 && items[from + 6].is("mode")   ? number(items[from + 7], 0xFFFF).value_or(0)
																							  : (messages_.error(items[0].place, "then relative, or mode M"), 0u);
			const auto start = four(items[from + 1]), end = four(items[from + 3]);
			out.push_back({kRotate, 1, {what << 16 | how, 0, 0, start[0], start[1], start[2], start[3], end[0], end[1], end[2], end[3], 0, seconds(items[from + 5], "s").value_or(0), 0, 0},
						   std::nullopt});
			return true;
		}
		// follow tracks [(TRACK, OBJECT), ...]
		if (items[0].is("follow") && items.size() == 3 && items[1].is("tracks") && items[2].kind == Item::Kind::List) {
			Command command{kTracks, 0, {static_cast<std::uint32_t>(items[2].elements.size())}, std::nullopt};
			for (const auto &element : items[2].elements) {
				const Item *part = element.size() == 1 ? &element[0] : nullptr;
				if (part == nullptr || part->kind != Item::Kind::Tuple || part->elements.size() != 2 || part->elements[0].size() != 1 || part->elements[1].empty()) {
					messages_.error(items[2].place, "follow tracks [(TRACK, OBJECT), ...]");
					return true;
				}
				const auto &object = part->elements[1];
				std::uint32_t number = 0;
				if (object.size() == 2 && object[0].is("object")) {
					number = this->number(object[1], 0xFF).value_or(0);
				} else {
					const std::uint32_t symbol = hash(object[0]);
					const auto found = std::ranges::find(objects_, std::optional(symbol));
					if (found == objects_.end() || std::ranges::count(objects_, std::optional(symbol)) != 1) {
						messages_.error(object[0].place, "not one object of the script: say it as object N");
					}
					number = static_cast<std::uint32_t>(found - objects_.begin());
				}
				std::vector<std::uint32_t> words(kPartWords, 0);
				words[0] = kPart;
				words[1] = this->number(part->elements[0][0], 0xFFFF).value_or(0) << 16 | (number & 0xFF) << 8;
				command.words.insert(command.words.end(), words.begin(), words.end());
			}
			out.push_back(std::move(command));
			return true;
		}
		// move character N to (X, Y, Z) of this|object N short D [level] [bits B] [with [W W W]]
		if (items[0].is("move") && items.size() >= 9) {
			std::size_t end = items.size();
			const auto more = withWords(items, end);
			std::vector<std::uint32_t> w(10, 0);
			const bool objectNumber = items[6].is("object");
			const std::size_t next = objectNumber ? 9 : 8;
			if (!items[1].is("character") || !items[3].is("to") || items[4].kind != Item::Kind::Tuple || items[4].elements.size() != 3 || !items[5].is("of") ||
				(!objectNumber && !items[6].is("this")) || end < next + 1 || !items[next - 1].is("short") || (more.size() != 0 && more.size() != 3)) {
				messages_.error(items[0].place, "move character N to (X, Y, Z) of this short D");
				return true;
			}
			w[0] = number(items[2]).value_or(0);
			for (std::size_t i = 0; i < 3; ++i) {
				w[1 + i] = items[4].elements[i].size() == 1 ? real(items[4].elements[i][0]).value_or(0) : 0;
			}
			w[8] = objectNumber ? number(items[7]).value_or(0) : kOwnTarget;
			w[7] = real(items[next]).value_or(0);
			w[9] = kMoveWay;
			for (std::size_t word = next + 1; word < end;) {
				if (items[word].is("level")) {
					w[9] |= kMoveLevel;
					++word;
				} else if (word + 1 < end && items[word].is("bits")) {
					w[9] |= number(items[word + 1]).value_or(0) & ~(0xFu | kMoveLevel);
					word += 2;
				} else {
					messages_.error(items[word].place, "then level, bits B, or with [W W W]");
					return true;
				}
			}
			for (std::size_t i = 0; i < more.size(); ++i) {
				w[4 + i] = more[i];
			}
			out.push_back({kMove, 0, w, std::nullopt});
			return true;
		}
		// event KIND at (X, Y, Z) [of this|object N] [reach R] [for Ds] [bits B] [by character N]
		if (items[0].is("event") && items.size() >= 4 && items[2].is("at") && items[3].kind == Item::Kind::Tuple && items[3].elements.size() == 3) {
			std::vector<std::uint32_t> w(8, 0);
			w[7] = number(items[1], 0x7FFF).value_or(0);
			for (std::size_t i = 0; i < 3; ++i) {
				w[1 + i] = items[3].elements[i].size() == 1 ? real(items[3].elements[i][0]).value_or(0) : 0;
			}
			for (std::size_t word = 4; word < items.size();) {
				if (word + 1 < items.size() && items[word].is("of") && items[word + 1].is("this")) {
					w[7] |= kEventOfObject;
					w[6] = kOwnTarget;
					word += 2;
				} else if (word + 2 < items.size() && items[word].is("of") && items[word + 1].is("object")) {
					w[7] |= kEventOfObject;
					w[6] = number(items[word + 2]).value_or(0);
					word += 3;
				} else if (word + 1 < items.size() && items[word].is("reach")) {
					w[7] |= kEventReach;
					w[4] = real(items[word + 1]).value_or(0);
					word += 2;
				} else if (word + 1 < items.size() && items[word].is("for")) {
					w[7] |= kEventLong;
					w[5] = seconds(items[word + 1], "s").value_or(0);
					word += 2;
				} else if (word + 1 < items.size() && items[word].is("bits")) {
					w[7] |= number(items[word + 1]).value_or(0) & ~(0x7FFFu | kEventReach | kEventLong | kEventOfObject);
					word += 2;
				} else if (word + 2 < items.size() && items[word].is("by") && items[word + 1].is("character")) {
					w[0] = number(items[word + 2]).value_or(0);
					word += 3;
				} else {
					messages_.error(items[word].place, "then of this, reach R, for Ds, bits B or by character N");
					return true;
				}
			}
			out.push_back({kEvent, 0, w, std::nullopt});
			return true;
		}
		// fade this|object N from A to B for Ss by R, R the change a second
		if (items[0].is("fade")) {
			const std::size_t from = items.size() > 1 && items[1].is("object") ? 3 : 2;
			if (items.size() != from + 8 || !(from == 3 || items[1].is("this")) || !items[from].is("from") || !items[from + 2].is("to") || !items[from + 4].is("for") ||
				!items[from + 6].is("by")) {
				messages_.error(items[0].place, "fade this|object N from A to B for Ss by R");
				return true;
			}
			out.push_back({kFade, 0,
						   {from == 3 ? number(items[2]).value_or(0) & 0xFFFF : kFadeOwn, real(items[from + 1]).value_or(0), real(items[from + 3]).value_or(0),
							real(items[from + 7]).value_or(0), seconds(items[from + 5], "s").value_or(0)},
						   std::nullopt});
			return true;
		}
		// blur
		if (items.size() == 1 && items[0].is("blur")) {
			out.push_back({kBlur, kStructure, std::vector<std::uint32_t>(7, 0), std::nullopt});
			return true;
		}
		// fire WEAPON from object N [at object M] toward (X, Y, Z) value V [plus (X, Y, Z)] [around self] [bits B] [with [W]]
		if (items[0].is("fire") && items.size() >= 9) {
			std::size_t end = items.size();
			const auto more = withWords(items, end);
			std::vector<std::uint32_t> w(10, 0);
			w[0] = (symbolNumber(items[1]) & 0xFF) << 16;
			std::size_t next = 2;
			const auto three = [&](const Item &item, std::size_t first) {
				if (item.kind != Item::Kind::Tuple || item.elements.size() != 3 || std::ranges::any_of(item.elements, [](const auto &e) { return e.size() != 1; })) {
					messages_.error(item.place, "three numbers, as (0, 0, -1)");
					return;
				}
				for (std::size_t i = 0; i < 3; ++i) {
					w[first + i] = real(item.elements[i][0]).value_or(0);
				}
			};
			if (!(items[next].is("from") && items[next + 1].is("object"))) {
				messages_.error(items[0].place, "fire WEAPON from object N toward (X, Y, Z) value V");
				return true;
			}
			w[1] = number(items[next + 2], 0xFF).value_or(0);
			next += 3;
			if (next + 2 < end && items[next].is("at") && items[next + 1].is("object")) {
				w[1] |= number(items[next + 2], 0xFF).value_or(0) << 8;
				next += 3;
			}
			if (next + 3 >= end || !items[next].is("toward") || !items[next + 2].is("value")) {
				messages_.error(items[0].place, "fire WEAPON from object N toward (X, Y, Z) value V");
				return true;
			}
			three(items[next + 1], 7);
			w[2] = real(items[next + 3]).value_or(0);
			next += 4;
			while (next < end) {
				if (next + 1 < end && items[next].is("plus")) {
					w[0] |= kFirePlus;
					three(items[next + 1], 4);
					next += 2;
				} else if (next + 1 < end && items[next].is("around") && items[next + 1].is("self")) {
					w[0] |= kFireAroundSelf;
					next += 2;
				} else if (next + 1 < end && items[next].is("bits")) {
					w[0] |= number(items[next + 1]).value_or(0) & ~(0x00FF0000u | kFirePlus | kFireAroundSelf);
					next += 2;
				} else {
					messages_.error(items[next].place, "then plus (X, Y, Z), around self, bits B, or with [W]");
					return true;
				}
			}
			w[3] = more.empty() ? 0 : more[0];
			out.push_back({kFire, 0, w, std::nullopt});
			return true;
		}
		// ask NAME [with [...]]
		if (items[0].is("ask") && items.size() >= 2) {
			std::size_t end = items.size();
			const auto more = withWords(items, end);
			if (end != 2) {
				messages_.error(items[0].place, "ask NAME, then with [...]");
				return true;
			}
			Command command{kAsk, kStructure, {symbolNumber(items[1])}, std::nullopt};
			command.words.insert(command.words.end(), more.begin(), more.end());
			out.push_back(std::move(command));
			return true;
		}
		// timer KIND for 10s [with [W]]
		if (items[0].is("timer") && items.size() >= 4) {
			std::size_t end = items.size();
			const auto more = withWords(items, end);
			if (end != 4 || !items[2].is("for") || more.size() > 1) {
				messages_.error(items[0].place, "timer KIND for 10s");
				return true;
			}
			const std::uint32_t time = seconds(items[3], "s").value_or(0);
			out.push_back({kTimer, kStructure, {more.empty() ? 0 : more[0], number(items[1]).value_or(0), time, time}, std::nullopt});
			return true;
		}
		// align N, break, loop forever, loop N times, begin, end
		if (items[0].is("align") && items.size() == 2) {
			out.push_back({kAlign, 0, std::vector<std::uint32_t>(number(items[1], 64).value_or(0), 0), std::nullopt});
			return true;
		}
		if (items.size() == 1 && (items[0].is("break") || items[0].is("begin") || items[0].is("end"))) {
			out.push_back(items[0].is("break") ? Command{kBreak, kStructure, {}, std::nullopt} : Command{kExpression, kStructure, {items[0].is("begin") ? kOpen : kClose}, std::nullopt});
			return true;
		}
		if (items[0].is("loop") && (items.size() == 2 || items.size() == 3)) {
			const bool forever = items.size() == 2 && items[1].is("forever");
			if (!forever && !(items.size() == 3 && items[2].is("times"))) {
				messages_.error(items[0].place, "loop forever, or loop N times");
				return true;
			}
			out.push_back({kLoop, kStructure, {1, forever ? 0xFFFFFFFF : number(items[1]).value_or(0)}, std::nullopt});
			return true;
		}
		// hide mark "NAME", show mark "NAME" [room N]
		if ((items[0].is("hide") || items[0].is("show")) && items.size() >= 3 && items[1].is("mark") && items[2].kind == Item::Kind::Text) {
			std::vector<std::uint8_t> bytes(items[2].text.begin(), items[2].text.end());
			bytes.push_back(0);
			bytes.resize((bytes.size() + 3) / 4 * 4, 0);
			Command command{kMark, kStructure, {}, std::nullopt};
			for (std::size_t i = 0; i < bytes.size(); i += 4) {
				std::uint32_t word = 0;
				for (std::size_t k = 0; k < 4; ++k) {
					word |= static_cast<std::uint32_t>(bytes[i + k]) << (8 * k);
				}
				command.words.push_back(word);
			}
			command.words.resize(command.words.size() + (items.size() == 5 && items[3].is("room") ? number(items[4], 8).value_or(0) : 0), 0);
			if (command.words.size() != kMarkName) {
				messages_.error(items[2].place, "a mark's name and its room are 32 bytes");
			}
			command.words.resize(kMarkName, 0);
			command.words.push_back(items[0].is("hide") ? 1 : 0);
			out.push_back(std::move(command));
			return true;
		}
		// note "TEXT" [room N]
		if (items[0].is("note") && items.size() >= 2 && items[1].kind == Item::Kind::Text && (items.size() == 2 || (items.size() == 4 && items[2].is("room")))) {
			Command command{kNote, 0, {0, 0xFFFFFFFF}, std::nullopt};
			std::vector<std::uint8_t> bytes(items[1].text.begin(), items[1].text.end());
			bytes.push_back(0);
			bytes.resize((bytes.size() + 3) / 4 * 4, 0);
			for (std::size_t i = 0; i < bytes.size(); i += 4) {
				std::uint32_t word = 0;
				for (std::size_t k = 0; k < 4; ++k) {
					word |= static_cast<std::uint32_t>(bytes[i + k]) << (8 * k);
				}
				command.words.push_back(word);
			}
			command.words.resize(command.words.size() + (items.size() == 4 ? number(items[3], 64).value_or(0) : 0), 0);
			out.push_back(std::move(command));
			return true;
		}
		// say [LINES] by WHO [and wait] [anyhow] [unusual] [bits B]
		if (items[0].is("say")) {
			if (items.size() < 4 || items[1].kind != Item::Kind::List || !items[2].is("by")) {
				messages_.error(items[0].place, "say [LINES] by WHO, then and wait, anyhow, as it has them");
				return true;
			}
			std::vector<std::uint32_t> lines;
			for (const auto &element : items[1].elements) {
				for (const Item &item : element) {
					lines.push_back(symbolNumber(item));
				}
			}
			const auto who = target(items[3]);
			std::uint32_t flags = kSayUsual;
			for (std::size_t word = 4; word < items.size();) {
				if (word + 1 < items.size() && items[word].is("and") && items[word + 1].is("wait")) {
					flags |= kSayWaits;
					word += 2;
				} else if (items[word].is("anyhow")) {
					flags |= kSayAnyhow;
					++word;
				} else if (items[word].is("unusual")) {
					flags &= ~kSayUsual;
					++word;
				} else if (word + 1 < items.size() && items[word].is("bits")) {
					flags |= number(items[word + 1], 0xFF).value_or(0) & ~(kSayWaits | kSayAnyhow | kSayUsual);
					word += 2;
				} else {
					messages_.error(items[word].place, "then and wait, anyhow, unusual or bits B");
					return true;
				}
			}
			if (lines.empty() || lines.size() > 0x7F) {
				messages_.error(items[1].place, "1 to 127 lines");
				return true;
			}
			const auto twice = static_cast<std::uint32_t>(2 * lines.size());
			Command command{kSay, 0, {0, flags | twice << 8 | twice << 16, 0, who[0], who[1]}, std::nullopt};
			for (std::size_t i = 0; i <= lines.size(); i += 2) {
				command.words.push_back((i < lines.size() ? lines[i] : 0) | (i + 1 < lines.size() ? lines[i + 1] << 16 : 0));
			}
			out.push_back(std::move(command));
			return true;
		}
		// set stance NAME of character N | of WHO, and set animation S where the word is no symbol's number
		if (items.size() >= 5 && items[0].is("set") && (items[1].is("animation") || items[1].is("stance")) && items[3].is("of")) {
			const std::uint32_t stance = items[1].is("stance") ? symbolNumber(items[2]) & 0xFFFF : number(items[2]).value_or(0);
			if (items.size() == 5) {
				const auto who = target(items[4]);
				out.push_back({kAnimation, 0, {0, stance, who[0], who[1]}, std::nullopt});
				return true;
			}
			if (items.size() == 6 && items[4].is("character")) {
				out.push_back({kAnimation, 0, {number(items[5]).value_or(0), stance, kSelf, kFound}, std::nullopt});
				return true;
			}
		}
		// set state S of WHO|nobody with [...] | zeros N
		if (items.size() >= 5 && items[0].is("set") && items[1].is("state") && items[3].is("of")) {
			std::size_t end = items.size();
			auto more = withWords(items, end);
			if (end == 7 && items[5].is("zeros")) {
				more.assign(number(items[6], 64).value_or(0), 0);
				end = 5;
			}
			if (end != 5) {
				messages_.error(items[0].place, "set state S of WHO, then with [...] or zeros N");
				return true;
			}
			const auto who = items[4].is("nobody") ? std::array<std::uint32_t, 2>{0, 0} : target(items[4]);
			Command command{kState, 0, {0, number(items[2]).value_or(0), who[0], who[1]}, std::nullopt};
			command.words.insert(command.words.end(), more.begin(), more.end());
			out.push_back(std::move(command));
			return true;
		}
		if (items.size() == 3 && items[1].is("sees")) {
			const auto viewer = target(items[0]), seen = target(items[2]);
			out.push_back({kInView, 0, {0, 0, 0, viewer[0], viewer[1], seen[0], seen[1]}, std::nullopt});
			return true;
		}
		if (items.size() == 1 && items[0].is("false")) {
			out.push_back({kFalse, kStructure, {}, std::nullopt});
			return true;
		}
		return false;
	}

	// sound NAME [at this | at object N] [at (X, Y, Z)] [at effect] [bits B], and stop sound NAME with the same.
	void sound(const std::vector<Item> &items, std::vector<Command> &out) {
		const bool ends = items[0].is("stop");
		std::size_t at = ends ? 2 : 1;
		Command command{kSound, kStructure, {ends ? kSoundEnds : kSoundBegins, 0, 0, 0, 0, 0, 0, 0}, std::nullopt};
		if (at >= items.size()) {
			messages_.error(items[0].place, "sound NAME");
			return;
		}
		command.words[1] = symbolNumber(items[at++]);
		while (at < items.size()) {
			if (at + 1 < items.size() && items[at].is("at") && items[at + 1].is("this")) {
				command.words[0] |= kAtObject;
				command.words[4] = kOwnObject;
				at += 2;
			} else if (at + 2 < items.size() && items[at].is("at") && items[at + 1].is("object")) {
				command.words[0] |= kAtObject;
				command.words[4] = number(items[at + 2], 0xFF).value_or(0);
				at += 3;
			} else if (at + 1 < items.size() && items[at].is("at") && items[at + 1].kind == Item::Kind::Tuple && items[at + 1].elements.size() == 3 &&
					   std::ranges::all_of(items[at + 1].elements, [](const auto &e) { return e.size() == 1; })) {
				command.words[0] |= kAtPlace;
				for (std::size_t i = 0; i < 3; ++i) {
					command.words[5 + i] = real(items[at + 1].elements[i][0]).value_or(0);
				}
				at += 2;
			} else if (at + 1 < items.size() && items[at].is("at") && items[at + 1].is("effect")) {
				command.words[0] |= kAtEffect;
				at += 2;
			} else if (at + 1 < items.size() && items[at].is("bits")) {
				command.words[0] |= number(items[at + 1]).value_or(0) & ~(kSoundBegins | kSoundEnds | kAtObject | kAtPlace | kAtEffect);
				at += 2;
			} else {
				messages_.error(items[at].place, "then at this, at object N, at (X, Y, Z), at effect or bits B");
				return;
			}
		}
		out.push_back(std::move(command));
	}

	// particles { words [...] colors [(T, R, G, B, A), ...] sizes [(T, K), ...] }: the places of the lists worked out.
	// light { words [16 words] reach [(T, A, B), ...] colors [(8 numbers), ...] }: the counts and places of its keys worked out.
	void light(const Item &block, std::vector<Command> &out) {
		Command command{kLight, kStructure, {}, std::nullopt};
		std::vector<std::uint32_t> reach, colors;
		std::size_t reachKeys = 0, colorKeys = 0;
		bool fixed = false;
		for (const Form &form : block.forms) {
			const auto &items = form.items;
			if (items.size() == 2 && items[0].is("words") && items[1].kind == Item::Kind::List && !fixed) {
				fixed = true;
				for (const auto &element : items[1].elements) {
					for (const Item &item : element) {
						command.words.push_back(number(item).value_or(0));
					}
				}
				continue;
			}
			const bool isReach = items.size() == 2 && items[0].is("reach"), isColor = items.size() == 2 && items[0].is("colors");
			if ((isReach || isColor) && items[1].kind == Item::Kind::List) {
				auto &into = isReach ? reach : colors;
				for (const auto &element : items[1].elements) {
					if (element.size() != 1 || element[0].kind != Item::Kind::Tuple || element[0].elements.size() != (isReach ? kReachKey : kColorKey)) {
						messages_.error(items[1].place, isReach ? "reach [(TIME, A, B), ...]" : "colors [(8 numbers), ...]");
						break;
					}
					for (const auto &value : element[0].elements) {
						into.push_back(value.size() == 1 ? real(value[0]).value_or(0) : 0);
					}
					++(isReach ? reachKeys : colorKeys);
				}
				continue;
			}
			messages_.error(form.place, "light: words [...], then reach [...] and colors [...]");
		}
		if (command.words.size() != kLightFixed || reachKeys > 0xFFFF || colorKeys > 0xFFFF) {
			messages_.error(block.place, "a light has 16 words");
			return;
		}
		// Places in bytes from the command, whose header is a word.
		command.words[kReachAt] = reachKeys == 0 ? 0 : static_cast<std::uint32_t>(4 * (command.words.size() + 1)) << 16 | static_cast<std::uint32_t>(reachKeys);
		command.words.insert(command.words.end(), reach.begin(), reach.end());
		command.words[kColorKeysAt] = colorKeys == 0 ? 0 : static_cast<std::uint32_t>(4 * (command.words.size() + 1)) << 16 | static_cast<std::uint32_t>(colorKeys);
		command.words.insert(command.words.end(), colors.begin(), colors.end());
		out.push_back(std::move(command));
	}

	void particles(const Item &block, std::vector<Command> &out) {
		Command command{kParticles, kStructure, {}, std::nullopt};
		std::vector<std::uint32_t> colors, sizes;
		bool fixed = false;
		for (const Form &form : block.forms) {
			const auto &items = form.items;
			if (items.size() == 2 && items[0].is("words") && items[1].kind == Item::Kind::List && !fixed) {
				fixed = true;
				for (const auto &element : items[1].elements) {
					for (const Item &item : element) {
						command.words.push_back(number(item).value_or(0));
					}
				}
				continue;
			}
			const bool color = items.size() == 2 && items[0].is("colors"), size = items.size() == 2 && items[0].is("sizes");
			if ((color || size) && items[1].kind == Item::Kind::List) {
				auto &into = color ? colors : sizes;
				for (const auto &element : items[1].elements) {
					if (element.size() != 1 || element[0].kind != Item::Kind::Tuple || element[0].elements.size() != (color ? kColor : kSize)) {
						messages_.error(items[1].place, color ? "colors [(TIME, RED, GREEN, BLUE, ALPHA), ...]" : "sizes [(TIME, FACTOR), ...]");
						break;
					}
					for (const auto &value : element[0].elements) {
						into.push_back(value.size() == 1 ? real(value[0]).value_or(0) : 0);
					}
				}
				continue;
			}
			messages_.error(form.place, "particles: words [...], then colors [...] and sizes [...]");
		}
		if (command.words.size() < kParticleFixed) {
			messages_.error(block.place, "particles have " + std::to_string(kParticleFixed) + " words at least");
			return;
		}
		// Places in bytes from the command, whose header is a word.
		command.words[kColorsAt] &= 0xFFFF;
		command.words[kSizesAt] &= 0xFFFF0000;
		if (!colors.empty()) {
			command.words[kColorsAt] |= static_cast<std::uint32_t>(4 * (command.words.size() + 1)) << 16;
		}
		command.words.insert(command.words.end(), colors.begin(), colors.end());
		if (!sizes.empty()) {
			command.words[kSizesAt] |= static_cast<std::uint32_t>(4 * (command.words.size() + 1));
		}
		command.words.insert(command.words.end(), sizes.begin(), sizes.end());
		out.push_back(std::move(command));
	}

	// The commands with words of their own; false if the line is none of them.
	bool worded(const std::vector<Item> &items, std::vector<Command> &out) {
		if (aiWorded(items, out)) {
			return true;
		}
		if (items[0].is("sound") || (items[0].is("stop") && items.size() > 1 && items[1].is("sound"))) {
			sound(items, out);
			return true;
		}
		const std::string_view first = items[0].kind == Item::Kind::Word ? std::string_view(items[0].text) : std::string_view();
		if (first == "set" || (items.size() >= 3 && (items[1].kind == Item::Kind::Symbol || items[1].is("has") || items[0].is("own")) && first != "op")) {
			valve(items, out);
		} else if (first == "wait") {
			wait(items, out);
		} else if (first == "chance" && items.size() == 2) {
			float value = 0;
			const auto [stop, error] = std::from_chars(items[1].text.data(), items[1].text.data() + items[1].text.size(), value);
			if (items[1].kind != Item::Kind::Number || error != std::errc{} || stop != items[1].text.data() + items[1].text.size()) {
				messages_.error(items[1].place, "chance and a number, as 0.5");
			}
			out.push_back({kChance, kStructure, {std::bit_cast<std::uint32_t>(value)}, std::nullopt});
		} else if (items.size() == 1 && valueOf(kJoins, first)) {
			out.push_back({kExpression, kStructure, {*valueOf(kJoins, first)}, std::nullopt});
		} else if ((first == "show" || first == "hide") && items.size() == 2) {
			std::uint32_t object = kItself;
			if (!items[1].is(kThis)) {
				const std::uint32_t symbol = hash(items[1]);
				const auto found = std::ranges::find(objects_, std::optional(symbol));
				if (found == objects_.end() || std::ranges::count(objects_, std::optional(symbol)) != 1) {
					messages_.error(items[1].place, "not one object of the script, after its symbols: say it with op 0x14");
				}
				object = static_cast<std::uint32_t>(found - objects_.begin());
			}
			out.push_back({kObjectState, kStructure, {object << 16 | (first == "show" ? 1u : 0u)}, std::nullopt});
		} else if (first == "call") {
			call(items, out);
		} else if (first == "stop" && items.size() == 3 && items[1].is("sequence")) {
			out.push_back({kStopSequence, kStructure, {symbolNumber(items[2])}, std::nullopt});
		} else if (first == "stop" && items.size() == 2) {
			out.push_back({kStopScript, kStructure, {symbolNumber(items[1])}, std::nullopt});
		} else {
			return false;
		}
		return true;
	}

	// place OBJECT at (x, y, z) [form 2], turn OBJECT to (x, y, z) [form 2]
	void named(const std::vector<Item> &items, std::vector<Command> &out) {
		const bool place = items[0].is("place");
		// place object 0x02F9 at (...): the high half as it is.
		if (items.size() >= 5 && items[1].is("object")) {
			std::vector<Item> rest(items.begin() + 2, items.end());
			rest.insert(rest.begin(), items[0]);
			objectHigh_ = number(items[2], 0xFFFF).value_or(0);
			named(rest, out);
			objectHigh_.reset();
			return;
		}
		const bool formed = items.size() == 6 && items[4].is("form");
		if ((items.size() != 4 && !formed) || !items[2].is(place ? "at" : "to") || items[3].kind != Item::Kind::Tuple || items[3].elements.size() != 3 ||
			std::ranges::any_of(items[3].elements, [](const auto &e) { return e.size() != 1; })) {
			messages_.error(items[0].place, place ? "place OBJECT at (X, Y, Z), with form 2 after it where it has that" : "turn OBJECT to (X, Y, Z), with form 2 after it where it has that");
			return;
		}
		const std::uint32_t symbol = objectHigh_ ? 0 : hash(items[1]);
		std::optional<std::size_t> object = objectHigh_;
		for (std::size_t i = 0; !objectHigh_ && i < objects_.size(); ++i) {
			if (objects_[i] == symbol) {
				object = object ? std::optional<std::size_t>() : std::optional(i);
				if (!object) {
					break;
				}
			}
		}
		if (!object) {
			messages_.error(items[1].place, "not one object of the script, after its symbols: say it with op 0x" + hex(place ? kPlace : kTurn, 2));
			return;
		}
		const std::uint32_t form = formed ? number(items[5], 0xFFFF).value_or(1) : 1;
		Command command{place ? kPlace : kTurn, kStructure, {static_cast<std::uint32_t>(*object) << 16 | form}, std::nullopt};
		for (const auto &element : items[3].elements) {
			command.words.push_back(real(element[0]).value_or(0));
		}
		out.push_back(std::move(command));
	}

	void statement(const Form &form, std::vector<Command> &out) {
		const auto &items = form.items;
		if (items[0].is("op")) {
			op(items, out);
			return;
		}
		if (items[0].is("place") || items[0].is("turn")) {
			named(items, out);
			return;
		}
		// wait until every 10f { CONDITIONS }
		if (items.size() == 5 && items[0].is("wait") && items[1].is("until") && items[2].is("every") && items[3].kind == Item::Kind::Number && items[4].kind == Item::Kind::Block) {
			const auto often = number(withoutUnit(items[3], items[3].text.ends_with("f") ? 1 : 0), 0xFF);
			if (!items[3].text.ends_with("f")) {
				messages_.error(items[3].place, "how often, in frames, as 10f");
			}
			out.push_back({kWaitUntil, kStructure, {often.value_or(0) << 8, 0}, commands(items[4].forms)});
			return;
		}
		if (items.size() == 2 && items[0].is("light") && items[1].kind == Item::Kind::Block) {
			light(items[1], out);
			return;
		}
		if (items.size() == 2 && items[0].is("particles") && items[1].kind == Item::Kind::Block) {
			particles(items[1], out);
			return;
		}
		if (worded(items, out)) {
			return;
		}
		// if { c } then { b } elseif { c } then { b } else { b }
		if (items[0].is("if")) {
			std::size_t at = 0;
			bool first = true;
			while (at < items.size()) {
				const bool conditional = items[at].is("if") || items[at].is("elseif");
				if (conditional && at + 3 < items.size() && items[at + 1].kind == Item::Kind::Block && items[at + 2].is("then") && items[at + 3].kind == Item::Kind::Block &&
					(first == items[at].is("if"))) {
					out.push_back({first ? kIf : kElseIf, kStructure, {0}, commands(items[at + 1].forms)});
					auto body = commands(items[at + 3].forms);
					out.insert(out.end(), std::make_move_iterator(body.begin()), std::make_move_iterator(body.end()));
					at += 4;
					first = false;
					continue;
				}
				if (!first && items[at].is("else") && at + 2 == items.size() && items[at + 1].kind == Item::Kind::Block) {
					out.push_back({kElse, kStructure, {0}, std::nullopt});
					auto body = commands(items[at + 1].forms);
					out.insert(out.end(), std::make_move_iterator(body.begin()), std::make_move_iterator(body.end()));
					at += 2;
					continue;
				}
				messages_.error(items[at].place, "if { CONDITIONS } then { ... }, then any elseif { CONDITIONS } then { ... }, then else { ... }");
				return;
			}
			out.push_back({kEndIf, kStructure, {0}, std::nullopt});
			return;
		}
		// while { c } then { b }, or while then { b } for ever
		if (items[0].is("while")) {
			const bool conditional = items.size() == 4 && items[1].kind == Item::Kind::Block && items[2].is("then") && items[3].kind == Item::Kind::Block;
			if (!conditional && !(items.size() == 3 && items[1].is("then") && items[2].kind == Item::Kind::Block)) {
				messages_.error(items[0].place, "while { CONDITIONS } then { ... }, or while then { ... }");
				return;
			}
			out.push_back({kWhile, kStructure, {conditional ? 0 : kWithout}, conditional ? std::optional(commands(items[1].forms)) : std::nullopt});
			auto body = commands(items.back().forms);
			out.insert(out.end(), std::make_move_iterator(body.begin()), std::make_move_iterator(body.end()));
			out.push_back({kEndWhile, kStructure, {0}, std::nullopt});
			return;
		}
		messages_.error(items[0].place, "not a command");
	}

	const Mission &mission_;
	Messages &messages_;
	std::vector<std::optional<std::uint32_t>> objects_;  // of the script being read
	std::vector<std::uint32_t> own_;                     // and its symbols
	std::optional<std::size_t> objectHigh_;              // of place object N, the high half as it is
};

}  // namespace

std::optional<Origin> originOf(const Mission &mission, Messages &messages, bool pinned) {
	Origin out;
	for (const Form &form : mission.forms) {
		const auto &items = form.items;
		// A game such as UCUS-98645 is read as a word, the minus against it, and a number.
		if (items.size() == 4 && items[0].is("game") && items[1].kind == Item::Kind::Word && items[2].is("-") && items[3].kind == Item::Kind::Number) {
			out.game = items[1].text + "-" + items[3].text;
		} else if (items.size() == 2 && items[0].is("base") && items[1].kind == Item::Kind::Text) {
			out.base = items[1].text;
		} else if (items.size() == 5 && items[0].is("pin")) {
			out.pin = {items[1].text, items[2].text, items[3].text, items[4].text};
		}
	}
	if (out.game.empty() || (pinned && (out.base.empty() || out.pin.hash.empty()))) {
		messages.error({}, pinned ? "a source of an entry says its game, its base and its pin, as the decompiler writes them" : "a source says its game");
		return std::nullopt;
	}
	return out;
}

std::string decompile(const Zanm &zanm, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known) {
	return Writer(zanm, known).run(game, base, pin);
}

std::optional<Zanm> compile(const Mission &mission, const Zanm &base, Messages &messages) { return Reader(mission, messages).run(base); }

}  // namespace socom::dsl
