#include "dsl/scripts.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>

#include "formats/names.h"

namespace socom::dsl {

namespace {

constexpr std::uint16_t kIf = 0x04, kElseIf = 0x05, kElse = 0x06, kEndIf = 0x07, kWhile = 0x2C, kEndWhile = 0x2D;
// The low half of WHILE's word: 1 without conditions, 0 with, in all 1,102 on FTB2; and the flags of all six, 2 in all 32,467.
constexpr std::uint32_t kWithout = 1;
constexpr std::uint8_t kStructure = 2;

// PLACE (15) and TURN (16): an object of the script in the high half of the first word, 1 or 2 in the low, then three floats
// (docs/re/characters.md, Where the player starts). Other first words of theirs are not known, and stay op lines.
constexpr std::uint16_t kPlace = 0x15, kTurn = 0x16;
// The language's own word player is also the symbol of that name, which the scripts place the player by.
constexpr std::string_view kPlayer = "player";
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
		if (hash == formats::nameHash(kPlayer)) {
			return std::string(kPlayer);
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

	// place player at (x, y, z), turn player to (x, y, z), with form 2 where the low half is 2.
	std::optional<std::string> named(const Command &command) const {
		if ((command.number != kPlace && command.number != kTurn) || command.flags != kStructure || command.words.size() != 4 || command.conditions) {
			return std::nullopt;
		}
		const std::uint32_t form = command.words[0] & 0xFFFF;
		const auto object = objectNamed(objects_, command.words[0]);
		const auto x = shortest(command.words[1]), y = shortest(command.words[2]), z = shortest(command.words[3]);
		if (!object || (form != 1 && form != 2) || !x || !y || !z) {
			return std::nullopt;
		}
		return std::string(command.number == kPlace ? "place " : "turn ") + name(*object) + (command.number == kPlace ? " at (" : " to (") + *x + ", " + *y + ", " + *z + ")" +
			   (form == 2 ? " form 2" : "");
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
				line(depth, op(command) + " {");
				conditions(depth + 1, command);
				line(depth, "}");
			} else {
				line(depth, named(command).value_or(op(command)));
			}
			++at;
		}
	}

	// A structural command as the disc has them all: one word, and flags 2. Others are op lines.
	static bool plain(const Command &command) { return command.words.size() == 1 && command.flags == kStructure; }

	const Zanm &zanm_;
	const std::map<std::uint32_t, std::string> &known_;
	std::vector<std::optional<std::uint32_t>> objects_;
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
		if (item.is(kPlayer)) {
			return formats::nameHash(kPlayer);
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
				// Its lists follow its symbols: with more or fewer, they move by two bytes each.
				const auto moved = 2 * (static_cast<std::int64_t>(own.size()) - static_cast<std::int64_t>(symbolCount));
				for (auto &[field, offset] : script.places) {
					if (offset >= 2 * symbolCount) {
						offset = static_cast<std::uint32_t>(static_cast<std::int64_t>(offset) + moved);
					}
				}
				objects_ = objectsOf(script, own.size(), own);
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

	// place OBJECT at (x, y, z) [form 2], turn OBJECT to (x, y, z) [form 2]
	void named(const std::vector<Item> &items, std::vector<Command> &out) {
		const bool place = items[0].is("place");
		const bool formed = items.size() == 6 && items[4].is("form");
		if ((items.size() != 4 && !formed) || !items[2].is(place ? "at" : "to") || items[3].kind != Item::Kind::Tuple || items[3].elements.size() != 3 ||
			std::ranges::any_of(items[3].elements, [](const auto &e) { return e.size() != 1; })) {
			messages_.error(items[0].place, place ? "place OBJECT at (X, Y, Z), with form 2 after it where it has that" : "turn OBJECT to (X, Y, Z), with form 2 after it where it has that");
			return;
		}
		const std::uint32_t symbol = hash(items[1]);
		std::optional<std::size_t> object;
		for (std::size_t i = 0; i < objects_.size(); ++i) {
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
		const std::uint32_t form = formed ? number(items[5], 2).value_or(1) : 1;
		if (form != 1 && form != 2) {
			messages_.error(items[5].place, "form 1 or 2");
		}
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
};

}  // namespace

std::string decompile(const Zanm &zanm, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known) {
	return Writer(zanm, known).run(game, base, pin);
}

std::optional<Zanm> compile(const Mission &mission, const Zanm &base, Messages &messages) { return Reader(mission, messages).run(base); }

}  // namespace socom::dsl
