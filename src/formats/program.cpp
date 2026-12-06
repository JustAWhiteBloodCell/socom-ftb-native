#include "formats/program.h"

#include <cmath>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x50, kAnimation = 0x68, kBlock = 0x1C, kObject = 8;
// Of the block's second word and the script's: how it starts.
constexpr std::uint32_t kStartsWithScript = 2, kStartsWhenLoaded = 1;
constexpr std::size_t kDeepest = 32;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "script: " + what}; }

std::uint32_t le16(std::span<const std::byte> bytes, std::size_t at) { return std::to_integer<std::uint32_t>(bytes[at]) | std::to_integer<std::uint32_t>(bytes[at + 1]) << 8; }

std::expected<std::vector<Command>, Error> parseCommands(std::span<const std::byte> entry, std::size_t at, std::size_t end, bool inside, const CommandWords &table) {
	std::vector<Command> out;
	while (at < end) {
		const std::size_t words = end - at >= 4 ? le16(entry, at + 2) >> 4 : 0;
		if (words == 0 || 4 * words > end - at) {
			return std::unexpected(corrupt("command"));
		}
		Command command;
		command.number = table.shared(static_cast<std::uint16_t>(le16(entry, at)));
		const std::size_t after = at + 4 * words;
		const bool tests = command.is(Op::If) || command.is(Op::ElseIf) || command.is(Op::While) || command.is(Op::WaitUntil);
		// Where its conditions begin, after operands.
		const std::size_t begin = !tests ? after : at + 4 + 4 * (command.is(Op::WaitUntil) ? table.waitUntilWords() : 1);
		if (begin > after || (tests && inside)) {
			return std::unexpected(corrupt("conditions"));
		}
		for (std::size_t k = at + 4; k < begin; k += 4) {
			command.operands.push_back(le32(entry, k));
		}
		if (tests) {
			auto conditions = parseCommands(entry, begin, after, true, table);
			if (!conditions) {
				return conditions;
			}
			command.conditions = std::move(*conditions);
		}
		out.push_back(std::move(command));
		at = after;
	}
	return out;
}

// Finds where each command leads. False if an If or a While is not closed in order with its own kind. The two kinds are matched
// apart, as the game marks them: an If and its arms by their depth in Ifs, a While by where its end is. So one may close inside the
// other: the first disc's BANG_VILLAGE has an If whose EndIf is in a While begun after it (docs/re/missions-ftb1.md).
bool join(std::vector<Command> &commands) {
	std::vector<std::vector<std::uint32_t>> ifs;    // the arms of each open If
	struct Loop {
		std::uint32_t at;
		std::vector<std::uint32_t> breaks;
	};
	std::vector<Loop> loops;
	for (std::uint32_t i = 0; i < commands.size(); ++i) {
		Command &command = commands[i];
		if (command.is(Op::If)) {
			ifs.push_back({i});
		} else if (command.is(Op::While)) {
			loops.push_back({i, {}});
		} else if (command.is(Op::ElseIf) || command.is(Op::Else)) {
			if (ifs.empty() || commands[ifs.back().back()].is(Op::Else)) {
				return false;
			}
			commands[ifs.back().back()].next = i;
			ifs.back().push_back(i);
		} else if (command.is(Op::EndIf)) {
			if (ifs.empty()) {
				return false;
			}
			commands[ifs.back().back()].next = i;
			for (const std::uint32_t arm : ifs.back()) {
				commands[arm].end = i;
			}
			ifs.pop_back();
		} else if (command.is(Op::EndWhile)) {
			if (loops.empty()) {
				return false;
			}
			commands[loops.back().at].next = i;
			command.next = loops.back().at;
			for (const std::uint32_t one : loops.back().breaks) {
				commands[one].next = i;
			}
			loops.pop_back();
		} else if (command.is(Op::Break)) {
			if (loops.empty()) {
				// Out of something that is not known here. It then ends its block.
				command.next = static_cast<std::uint32_t>(commands.size());
			} else {
				loops.back().breaks.push_back(i);
			}
		}
		if (ifs.size() + loops.size() > kDeepest) {
			return false;
		}
	}
	return ifs.empty() && loops.empty();
}

}  // namespace

std::uint16_t CommandWords::shared(std::uint16_t number) const {
	for (const Range &range : ranges_) {
		if (number >= range.first && number <= range.last) {
			return static_cast<std::uint16_t>(range.onto + (number - range.first));
		}
	}
	return static_cast<std::uint16_t>(kOwn | number);
}

CommandWords ftb2Words() { return CommandWords({{0, 0xFFFF, 0}}, 2); }

std::expected<Program, Error> parseProgram(std::span<const std::byte> entry) { return readProgram(entry, ftb2Words()); }

namespace {

// The scripts of one header of FTB2's layout at base, as part of a dialog (0 for the entry's own).
std::expected<void, Error> readScripts(std::span<const std::byte> entry, std::size_t base, std::uint32_t dialog, const CommandWords &table, Program &out) {
	const std::size_t symbolList = le32(entry, base + 0x20);
	if (!node::fits(entry, symbolList, 8)) {
		return std::unexpected(corrupt("symbols"));
	}
	const std::size_t symbols = le32(entry, symbolList), symbolCount = le32(entry, symbolList + 4);
	if (symbolCount > entry.size() / 4 || !node::fits(entry, symbols, 4 * symbolCount)) {
		return std::unexpected(corrupt("symbols"));
	}
	const auto places = node::readList(entry, base + 0x40);
	if (!places) {
		return std::unexpected(places.error());
	}
	// Hostile scripts could share what they are made of.
	std::size_t budget = entry.size();
	for (const std::size_t at : *places) {
		if (!node::fits(entry, at, kAnimation)) {
			return std::unexpected(corrupt("script outside the entry"));
		}
		const std::size_t own = le32(entry, at + 0x28), ownCount = le32(entry, at + 0x2C), code = le32(entry, at + 0x60), length = le32(entry, at + 0x64);
		if (ownCount > entry.size() / 2 || !node::fits(entry, own, 2 * ownCount) || !node::fits(entry, code, length) || kAnimation + 2 * ownCount + length > budget) {
			return std::unexpected(corrupt("script"));
		}
		budget -= kAnimation + 2 * ownCount + length;
		Script script;
		script.starts = (le32(entry, at + 4) & 0xF) == kStartsWhenLoaded;
		script.dialog = dialog;
		for (std::size_t i = 0; i < ownCount; ++i) {
			const std::size_t number = le16(entry, own + 2 * i);
			if (number >= symbolCount) {
				return std::unexpected(corrupt("symbol"));
			}
			script.symbols.push_back(le32(entry, symbols + 4 * number));
		}
		const std::size_t objects = le32(entry, at + 0x44), objectCount = std::to_integer<std::size_t>(entry[at + 0x3A]);
		if (objectCount != 0 && !node::fits(entry, objects, kObject * objectCount)) {
			return std::unexpected(corrupt("objects"));
		}
		for (std::size_t i = 0; i < objectCount; ++i) {
			// What else an object has is not known.
			const std::size_t symbol = std::to_integer<std::size_t>(entry[objects + kObject * i + 1]);
			script.objects.push_back(symbol < script.symbols.size() ? script.symbols[symbol] : 0);
		}
		// The low byte says which of its symbols is its name.
		const std::size_t named = le32(entry, at) & 0xFF;
		if (named >= script.symbols.size()) {
			return std::unexpected(corrupt("no name"));
		}
		script.name = script.symbols[named];
		for (std::size_t block = code; block < code + length;) {
			const std::size_t size = node::fits(entry, block, kBlock) ? le32(entry, block + 0xC) : 0;
			const std::size_t name = size != 0 ? le32(entry, block) : 0;
			if (size < kBlock || size > code + length - block || name >= script.symbols.size()) {
				return std::unexpected(corrupt("block"));
			}
			auto commands = parseCommands(entry, block + kBlock, block + size, false, table);
			if (!commands) {
				return std::unexpected(commands.error());
			}
			if (!join(*commands)) {
				return std::unexpected(corrupt("commands that do not nest"));
			}
			script.blocks.push_back({script.symbols[name], (le32(entry, block + 4) & 0xFF) == kStartsWithScript, std::move(*commands)});
			block += size;
		}
		out.scripts.push_back(std::move(script));
	}
	return {};
}

}  // namespace

std::expected<Program, Error> readProgram(std::span<const std::byte> entry, const CommandWords &table) {
	if (entry.size() < kHeader + 4) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const auto shift = headerShift(entry);
	if (!shift) {
		return std::unexpected(corrupt("size of its header"));
	}
	Program out;
	if (auto scripts = readScripts(entry, *shift, 0, table, out); !scripts) {
		return std::unexpected(scripts.error());
	}
	auto motions = parseMotions(entry);
	if (!motions) {
		return std::unexpected(motions.error());
	}
	out.motions = std::move(*motions);
	return out;
}

std::expected<Program, Error> readScene(std::span<const std::byte> entry, const CommandWords &table) {
	auto out = readProgram(entry, table);
	if (!out) {
		return out;
	}
	// The words more are where the dialogs' modules are: each a header of FTB2's layout from its word 5, whose word 6 is the dialog's name.
	constexpr std::size_t kModule = 0x14;
	for (std::size_t word = 0x14; word < 0x14 + *headerShift(entry); word += 4) {
		const std::size_t at = le32(entry, word);
		if (at < kModule || !node::fits(entry, at - kModule, kHeader + 4)) {
			return std::unexpected(corrupt("a dialog's scripts outside the entry"));
		}
		const std::size_t base = at - kModule;
		if (auto scripts = readScripts(entry, base, le32(entry, base + 0x18), table, *out); !scripts) {
			return std::unexpected(scripts.error());
		}
	}
	return out;
}

std::expected<std::vector<std::pair<std::uint32_t, std::uint32_t>>, Error> parseVariables(std::span<const std::byte> entry) {
	if (entry.size() % 8 != 0) {
		return std::unexpected(corrupt("variables"));
	}
	std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
	for (std::size_t at = 0; at < entry.size(); at += 8) {
		out.emplace_back(le32(entry, at), le32(entry, at + 4) & 0xFFFFFF);
	}
	return out;
}

std::vector<std::uint32_t> linesOf(const Script &script, const Command &command) {
	constexpr std::size_t kFirst = 5;
	const std::size_t count = command.operands.size() < kFirst ? 0 : (command.operands[1] >> 16 & 0xFF) / 2;
	std::vector<std::uint32_t> out;
	for (std::size_t i = 0; i < count && kFirst + i / 2 < command.operands.size(); ++i) {
		const std::uint32_t symbol = command.operands[kFirst + i / 2] >> 16 * (i % 2) & 0xFFFF;
		if (symbol < script.symbols.size() && script.symbols[symbol] != 0) {
			out.push_back(script.symbols[symbol]);
		}
	}
	return out;
}

std::set<std::pair<std::uint32_t, std::size_t>> reached(const Program &program) {
	std::set<std::pair<std::size_t, std::size_t>> blocks;  // by the script's place
	std::set<std::size_t> scripts, scenes;
	std::vector<std::pair<std::size_t, std::size_t>> next;
	const auto add = [&](std::size_t script, std::size_t block) {
		if (blocks.insert({script, block}).second) {
			next.emplace_back(script, block);
		}
	};
	const auto reach = [&](std::uint32_t name, bool scene) {
		for (std::size_t i = 0; i < program.scripts.size() && name != 0; ++i) {
			const auto &own = program.scripts[i].blocks;
			if (program.scripts[i].name != name) {
				continue;
			}
			const bool fresh = scripts.insert(i).second;
			for (std::size_t b = 0; fresh && b < own.size(); ++b) {
				if (own[b].starts) {
					add(i, b);
				}
			}
			if (scene && scenes.insert(i).second) {
				for (std::size_t b = own.size(); b-- > 0;) {
					if (!own[b].starts) {
						add(i, b);
						break;
					}
				}
			}
		}
	};
	for (const Script &script : program.scripts) {
		if (script.starts) {
			reach(script.name, false);
		}
	}
	while (!next.empty()) {
		const auto [at, number] = next.back();
		next.pop_back();
		const Script &script = program.scripts[at];
		const auto symbol = [&](std::uint32_t n) { return n < script.symbols.size() ? script.symbols[n] : 0; };
		for (const Command &command : script.blocks[number].commands) {
			constexpr std::uint32_t kNameByte = 24;
			if (command.operands.empty()) {
				continue;
			}
			if (command.is(Op::CallAnimation) || command.is(Op::Cinema)) {
				reach(symbol(command.is(Op::Cinema) ? command.operands[0] : command.operands[0] >> kNameByte), command.is(Op::Cinema));
			} else if (command.is(Op::CallSequence)) {
				const auto found = std::ranges::find(script.blocks, symbol(command.operands[0]), &Block::name);
				if (found != script.blocks.end() && found->name != 0) {
					add(at, static_cast<std::size_t>(found - script.blocks.begin()));
				}
			}
		}
	}
	std::set<std::pair<std::uint32_t, std::size_t>> out;
	for (const auto &[script, block] : blocks) {
		out.insert({program.scripts[script].name, block});
	}
	return out;
}

std::optional<Placing> sceneEnd(const Program &program, const std::set<std::pair<std::uint32_t, std::size_t>> &reached, std::uint32_t name) {
	// docs/re/scenes.md: the number of parts, then fifteen words for each, the second with the track in its high half and the object in its second byte.
	constexpr std::size_t kFirst = 2, kPart = 15, kMostParts = 64;
	for (const Script &script : program.scripts) {
		for (std::size_t b = 0; b < script.blocks.size(); ++b) {
			if (!reached.contains({script.name, b})) {
				continue;
			}
			for (const Command &command : script.blocks[b].commands) {
				const std::size_t parts = command.is(Op::Motion) && !command.operands.empty() ? std::min<std::size_t>(command.operands[0], kMostParts) : 0;
				for (std::size_t i = 0; i < parts && kFirst + kPart * i < command.operands.size(); ++i) {
					const std::uint32_t word = command.operands[kFirst + kPart * i];
					const std::size_t object = word >> 8 & 0xFF, track = script.motions + (word >> 16);
					if (object >= script.objects.size() || script.objects[object] != name || track >= program.motions.size()) {
						continue;
					}
					const Motion &motion = program.motions[track];
					const auto place = motion.placeAt(motion.length());
					if (!place) {
						continue;
					}
					// The turn about y, and they look along their own -z (as findPlacing has it).
					constexpr float kHalf = 3.14159265F;
					const auto turn = motion.turnAt(motion.length());
					const float yaw = turn ? 2 * std::atan2((*turn)[1], (*turn)[3]) : 0;
					return Placing{*place, std::remainder(yaw + kHalf, 2 * kHalf)};
				}
			}
		}
	}
	return std::nullopt;
}

}  // namespace socom::formats
