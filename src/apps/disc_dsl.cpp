// Reads every ZANM entry of a disc into the mission language's parts and writes it anew, then the same through source: its
// scripts decompiled, read back and compiled on it as their base; and every VALV, MSNd, AIMm, ACTN, UNIV, CHAR and ZRDR entry through source. The bytes
// must be the disc's each time (R1 of docs/design/mission-dsl.md). Nothing is written to files.
#include <algorithm>
#include <ranges>
#include <cstdio>
#include <map>

#include "cache/sha256.h"
#include "dsl/actions.h"
#include "dsl/aimm.h"
#include "dsl/characters.h"
#include "dsl/minl.h"
#include "dsl/universe.h"
#include "dsl/msnd.h"
#include "dsl/scripts.h"
#include "dsl/variables.h"
#include "dsl/zrdr.h"
#include "formats/mission.h"
#include "formats/names.h"
#include "formats/program.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_dsl IMAGE\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	const auto game = vfs::discId(*tree);
	if (!game) {
		std::fprintf(stderr, "%s\n", game.error().message.c_str());
		return 1;
	}
	std::map<std::string, int> counts;
	for (const auto &[key, file] : tree->entries()) {
		if (!key.ends_with(".zdb")) {
			continue;
		}
		formats::FileSource source(*tree, file);
		const auto zdb = formats::Zdb::open(source);
		for (const auto &entry : zdb ? zdb->entries() : std::vector<formats::ZdbEntry>{}) {
			if (entry.typeName() == "ZRDR" && !entry.dependency) {
				++counts["ZRDR entries"];
				const auto data = zdb->load(entry);
				const auto read = data ? dsl::readZrdr(*data) : std::unexpected(data.error().message);
				if (!read || dsl::writeZrdr(*read) != *data) {
					std::printf("%s %s: ZRDR %s\n", file.path.c_str(), entry.name.c_str(), read ? "not written as it was" : read.error().c_str());
					++counts["not the same"];
					continue;
				}
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				const std::string text = dsl::decompileZrdr(*read, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "ZRDR", cache::toHex(cache::sha256(*data))});
				dsl::Messages messages;
				const auto again = dsl::compileZrdr(dsl::read(entry.name + ".mission", text, messages), messages);
				if (!again || dsl::writeZrdr(*again) != *data) {
					std::printf("%s %s: ZRDR not the same through source%s%s\n", file.path.c_str(), entry.name.c_str(), messages.all().empty() ? "" : ": ",
								messages.all().empty() ? "" : messages.all().front().text.c_str());
					++counts["not the same through source"];
				} else {
					++counts["ZRDR the same through source"];
				}
				continue;
			}
			if (entry.typeName() == "CHAR" && !entry.dependency) {
				++counts["CHAR entries"];
				const auto data = zdb->load(entry);
				const auto read = data ? dsl::readCharacters(*data) : std::unexpected(data.error().message);
				if (!read || dsl::writeCharacters(*read) != *data) {
					std::printf("%s %s: CHAR %s\n", file.path.c_str(), entry.name.c_str(), read ? "not written as it was" : read.error().c_str());
					++counts["not the same"];
					continue;
				}
				counts["characters"] += static_cast<int>(read->characters.size());
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				const std::string text = dsl::decompileCharacters(*read, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "CHAR", cache::toHex(cache::sha256(*data))});
				dsl::Messages messages;
				const auto again = dsl::compileCharacters(dsl::read(entry.name + ".mission", text, messages), messages);
				if (!again || dsl::writeCharacters(*again) != *data) {
					std::printf("%s %s: CHAR not the same through source%s%s\n", file.path.c_str(), entry.name.c_str(), messages.all().empty() ? "" : ": ",
								messages.all().empty() ? "" : messages.all().front().text.c_str());
					++counts["not the same through source"];
				} else {
					++counts["CHAR the same through source"];
				}
				continue;
			}
			if (entry.typeName() == "MINl" && !entry.dependency) {
				++counts["MINl entries"];
				const auto data = zdb->load(entry);
				const auto minl = data ? dsl::readMinl(*data) : std::unexpected(data.error().message);
				if (!minl || dsl::writeMinl(*minl) != *data) {
					std::printf("%s %s: MINl %s\n", file.path.c_str(), entry.name.c_str(), minl ? "not written as it was" : minl.error().c_str());
					++counts["not the same"];
				} else {
					++counts["MINl the same"];
					counts["MINl missions"] += static_cast<int>(std::ranges::count_if(minl->records, [](const dsl::MinlRecord &r) { return r.mission.has_value(); }));
				}
				continue;
			}
			if (entry.typeName() == "UNIV" && !entry.dependency) {
				++counts["UNIV entries"];
				const auto data = zdb->load(entry);
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				const auto text = data ? dsl::decompileUniverse(*data, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "UNIV", cache::toHex(cache::sha256(*data))})
									   : std::unexpected(data.error().message);
				dsl::Messages messages;
				const auto again = text ? dsl::compileUniverse(dsl::read(entry.name + ".mission", *text, messages), *data, messages) : std::nullopt;
				// Laid over the base: the same, and also over an entry with those words cleared.
				auto cleared = data ? *data : std::vector<std::byte>{};
				if (cleared.size() >= 0xAC) {
					std::fill(cleared.begin() + 0x40, cleared.begin() + 0xAC, std::byte{0x77});
				}
				const auto over = text && data ? dsl::compileUniverse(dsl::read(entry.name + ".mission", *text, messages), cleared, messages) : std::nullopt;
				const bool restored = over && std::equal(over->begin() + 0x40, over->begin() + 0x4C, data->begin() + 0x40) && std::equal(over->begin() + 0xA0, over->begin() + 0xAC, data->begin() + 0xA0);
				if (!again || *again != *data || !restored) {
					std::printf("%s %s: UNIV not the same through source%s%s\n", file.path.c_str(), entry.name.c_str(), messages.all().empty() ? "" : ": ", messages.all().empty() ? "" : messages.all().front().text.c_str());
					++counts["not the same through source"];
				} else {
					++counts["UNIV the same through source"];
				}
				continue;
			}
			if (entry.typeName() == "ACTN" && !entry.dependency) {
				++counts["ACTN entries"];
				const auto data = zdb->load(entry);
				const auto actions = data ? dsl::readActions(*data) : std::unexpected(data.error().message);
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				const std::string text = actions ? dsl::decompileActions(*actions, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "ACTN", cache::toHex(cache::sha256(*data))}) : "";
				dsl::Messages messages;
				const auto again = actions ? dsl::compileActions(dsl::read(entry.name + ".mission", text, messages), messages) : std::nullopt;
				if (!actions || dsl::writeActions(*actions) != *data || !again || dsl::writeActions(*again) != *data) {
					std::printf("%s %s: ACTN not the same through source\n", file.path.c_str(), entry.name.c_str());
					++counts["not the same through source"];
				} else {
					++counts["ACTN the same through source"];
				}
				continue;
			}
			if (entry.typeName() == "AIMm" && !entry.dependency) {
				// Maps of a mission: written anew, and through source; the tree stays where it is.
				++counts["AIMm entries"];
				const auto data = zdb->load(entry);
				const auto aimm = data ? dsl::readAimm(*data) : std::unexpected(data.error().message);
				if (!aimm) {
					++counts["AIMm of another form"];
					continue;
				}
				const auto written = dsl::writeAimm(*aimm);
				if (!written || *written != *data) {
					std::size_t first = 0;
					while (written && first < std::min(written->size(), data->size()) && (*written)[first] == (*data)[first]) {
						++first;
					}
					std::printf("%s %s: AIMm not written as it was, from %zX of %zX (%zX)\n", file.path.c_str(), entry.name.c_str(), first, data->size(), written ? written->size() : 0);
					++counts["not the same"];
					continue;
				}
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				const std::string text = dsl::decompileAimm(*aimm, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "AIMm", cache::toHex(cache::sha256(*data))});
				dsl::Messages messages;
				const auto again = dsl::compileAimm(dsl::read(entry.name + ".mission", text, messages), messages);
				const auto through = again ? dsl::writeAimm(*again) : std::unexpected(std::string("not compiled"));
				if (!through || *through != *data) {
					std::printf("%s %s: AIMm not the same through source\n", file.path.c_str(), entry.name.c_str());
					++counts["not the same through source"];
				} else {
					++counts["AIMm the same through source"];
				}
				// Grown in source: a map like the first, with its box and its regions, as the engine reads it; and read again by ours, the same.
				const auto before = formats::parseRegions(*data);
				dsl::Messages told;
				const auto more = before ? dsl::compileAimm(dsl::read(entry.name + ".mission", text + "\nmap like @0 {\n}\n", told), told) : std::nullopt;
				const auto grown = more ? dsl::writeAimm(*more) : std::unexpected(std::string(told.all().empty() ? "not compiled" : told.all().front().text));
				const auto after = grown ? formats::parseRegions(*grown) : std::unexpected(formats::Error{});
				const auto back = grown ? dsl::readAimm(*grown) : std::unexpected(std::string());
				if (before && after && back && *back == *more && after->maps.size() == before->maps.size() + 1 && after->maps.back().low == before->maps.front().low &&
					after->maps.back().high == before->maps.front().high &&
					std::ranges::count(after->regions, before->maps.size(), &formats::Regions::Region::map) == std::ranges::count(before->regions, std::size_t{0}, &formats::Regions::Region::map)) {
					++counts["AIMm grown, as the engine reads it"];
				} else if (before) {
					std::printf("%s %s: AIMm grown is not read so%s%s\n", file.path.c_str(), entry.name.c_str(), after ? "" : ": ",
								!grown ? grown.error().c_str() : !after ? after.error().message.c_str() : "");
					++counts["not grown"];
				}
				continue;
			}
			if (entry.typeName() == "MSNd" && !entry.dependency) {
				// Missions: written anew, and through source, where every word of them is.
				++counts["MSNd entries"];
				const auto data = zdb->load(entry);
				const auto msnd = data ? dsl::readMsnd(*data) : std::unexpected(data.error().message);
				if (!msnd || dsl::writeMsnd(*msnd) != *data) {
					std::printf("%s %s: MSNd %s\n", file.path.c_str(), entry.name.c_str(), msnd ? "not written as it was" : msnd.error().c_str());
					++counts["not the same"];
					continue;
				}
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				// The regions of the maps beside it by their names.
				std::map<std::uint32_t, std::string> regions;
				for (const auto &other : zdb->entries()) {
					const auto maps = other.typeName() == "AIMm" && !other.dependency ? zdb->load(other) : std::unexpected(disc::Error{});
					if (const auto aimm = maps ? dsl::readAimm(*maps) : std::unexpected(std::string())) {
						regions.merge(dsl::regionNames(*aimm));
					}
				}
				counts["MSNd regions by name"] += static_cast<int>(std::ranges::count_if(msnd->sections[2], [&](const dsl::MsndRecord &task) {
					const auto found = task.vectors.find(0x54);
					return found != task.vectors.end() && std::ranges::any_of(found->second.words, [&](std::uint32_t number) { return regions.contains(number); });
				}));
				const std::string text = dsl::decompileMsnd(*msnd, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "MSNd", cache::toHex(cache::sha256(*data))}, {}, regions);
				dsl::Messages messages;
				const auto again = dsl::compileMsnd(dsl::read(entry.name + ".mission", text, messages), messages, regions);
				if (!again || dsl::writeMsnd(*again) != *data) {
					std::printf("%s %s: MSNd not the same through source%s%s\n", file.path.c_str(), entry.name.c_str(), messages.all().empty() ? "" : ": ",
								messages.all().empty() ? "" : messages.all().front().text.c_str());
					++counts["not the same through source"];
				} else {
					++counts["MSNd the same through source"];
				}
				// Grown in source: a task like the first, an objective like the first that needs it, a group like the first and an area
				// of it alone, as the engine reads them.
				const auto before = formats::parseMission(*data);
				if (before && !before->tasks.empty() && !before->objectives.empty() && !before->groups.empty() && !before->areas.empty() && text.contains("\ntasks {\n") &&
					text.contains("\nobjectives {\n") && text.contains("\ngroups {\n") && text.contains("\nareas {\n")) {
					std::string grown = text;
					// From the last section to the first, so that the places found stay.
					for (const auto &[section, record] : {std::pair<std::string, std::string>{"\ngroups {\n", "\tgroup like @0 {\n\t}\n"},
														  {"\nareas {\n", "\tarea like @0 {\n\t\tgroups [[" + std::to_string(before->groups.size()) + "]]\n\t}\n"},
														  {"\ntasks {\n", "\ttask like @0 {\n\t}\n"},
														  {"\nobjectives {\n", "\tobjective like @0 {\n\t\tneeds [[" + std::to_string(before->tasks.size()) + "]]\n\t}\n"}}) {
						grown.insert(grown.find("\n}\n", grown.find(section)) + 1, record);
					}
					dsl::Messages told;
					const auto more = dsl::compileMsnd(dsl::read(entry.name + ".mission", grown, told), told, regions);
					std::optional<formats::Mission> after;
					if (more) {
						if (auto parsed = formats::parseMission(dsl::writeMsnd(*more))) {
							after = std::move(*parsed);
						}
					}
					if (after && after->tasks.size() == before->tasks.size() + 1 && after->objectives.size() == before->objectives.size() + 1 &&
						after->tasks.back().kind == before->tasks.front().kind && after->objectives.back().sets == std::vector<std::vector<std::size_t>>{{before->tasks.size()}} &&
						after->objectives.back().variable == before->objectives.front().variable && after->groups.size() == before->groups.size() + 1 &&
						after->areas.size() == before->areas.size() + 1 && after->areas.back().groups == std::vector<std::size_t>{before->groups.size()} &&
						after->groups.back().cells == before->groups.front().cells) {
						++counts["MSNd grown, as the engine reads it"];
					} else {
						std::printf("%s %s: MSNd grown is not read so%s%s\n", file.path.c_str(), entry.name.c_str(), told.all().empty() ? "" : ": ",
									told.all().empty() ? "" : told.all().front().text.c_str());
						++counts["not grown"];
					}
				}
				continue;
			}
			if (entry.typeName() == "VALV" && !entry.dependency) {
				// Starting values: through source, with nothing of a base.
				++counts["VALV entries"];
				const auto data = zdb->load(entry);
				const std::string folder = file.path.substr(0, file.path.rfind('/'));
				const std::string text = data ? dsl::decompileVariables(*data, *game, folder, {file.path.substr(folder.size() + 1), entry.name, "VALV", cache::toHex(cache::sha256(*data))}) : "";
				dsl::Messages messages;
				const auto again = data ? dsl::compileVariables(dsl::read(entry.name + ".mission", text, messages), messages) : std::nullopt;
				if (!again || *again != *data) {
					std::printf("%s %s: VALV not the same through source\n", file.path.c_str(), entry.name.c_str());
					++counts["not the same through source"];
				} else {
					++counts["VALV the same through source"];
				}
				continue;
			}
			if (entry.typeName() != "ZANM" || entry.dependency) {
				continue;
			}
			++counts["ZANM entries"];
			const auto data = zdb->load(entry);
			const auto zanm = data ? dsl::readZanm(*data) : std::unexpected(dsl::ZanmError{data.error().message});
			if (!zanm) {
				std::printf("%s %s: %s\n", file.path.c_str(), entry.name.c_str(), zanm.error().what.c_str());
				++counts["not read"];
				continue;
			}
			counts["scripts"] += static_cast<int>(zanm->scripts.size());
			if (dsl::writeZanm(*zanm) != *data) {
				std::printf("%s %s: not written as it was\n", file.path.c_str(), entry.name.c_str());
				++counts["not the same"];
				continue;
			}
			++counts["the same"];
			if (zanm->scripts.empty()) {
				continue;
			}
			const std::string folder = file.path.substr(0, file.path.rfind('/'));
			const dsl::Pin pin{file.path.substr(folder.size() + 1), entry.name, "ZANM", cache::toHex(cache::sha256(*data))};
			const std::string text = dsl::decompile(*zanm, *game, folder, pin);
			dsl::Messages messages;
			const dsl::Mission mission = dsl::read(entry.name + ".mission", text, messages);
			const auto again = messages.failed() ? std::nullopt : dsl::compile(mission, *zanm, messages);
			if (!again || dsl::writeZanm(*again) != *data) {
				std::printf("%s %s: not the same through source%s\n", file.path.c_str(), entry.name.c_str(), messages.all().empty() ? "" : (": " + dsl::describe(messages.all().front(), mission)).c_str());
				++counts["not the same through source"];
				continue;
			}
			++counts["the same through source"];
			counts["lines of source"] += static_cast<int>(std::ranges::count(text, '\n'));
			// Grown in source: a script like the first, with its blocks and one symbol more, its name, as the engine reads it.
			const auto first = text.find("\nscript @0 {\n"), firstEnd = first == std::string::npos ? first : text.find("\n}\n", first);
			const auto before = formats::parseProgram(*data);
			if (first == std::string::npos || firstEnd == std::string::npos || !before || before->scripts.empty() || !zanm->scripts[0].coded) {
				continue;
			}
			std::string body = text.substr(first + 1, firstEnd + 3 - first - 1);
			body.replace(0, std::string_view("script @0 {").size(), "script grown_one like @0 {");
			body.insert(body.find("]", body.find("\tsymbols [")), " grown_one");
			std::string grown = text;
			grown.insert(grown.find("]", grown.find("\nsymbols [")), " grown_one");
			grown += "\n" + body;
			dsl::Messages told;
			const auto more = dsl::compile(dsl::read(entry.name + ".mission", grown, told), *zanm, told);
			std::optional<formats::Program> after;
			bool aligned = true;
			if (more) {
				const auto bytes = dsl::writeZanm(*more);
				if (auto parsed = formats::parseProgram(bytes)) {
					after = std::move(*parsed);
				}
				// Code and lists at multiples of 4, and the base's scripts with their lists byte for byte, as the game sizes a list by where
				// the next thing begins.
				const auto read = dsl::readZanm(bytes);
				aligned = read && read->scripts.size() == zanm->scripts.size() + 1 &&
						  std::ranges::all_of(std::views::iota(std::size_t{0}, zanm->scripts.size()), [&](std::size_t i) { return read->scripts[i].lists == zanm->scripts[i].lists; });
				const auto word = [&](std::size_t at) {
					return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
						   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
				};
				const std::size_t shift = word(4) == 0x18 ? 4 : 0;
				for (std::size_t list = word(64 + shift); list < word(68 + shift); list += 4) {
					const std::size_t record = word(list);
					aligned = aligned && (word(record + 0x60) % 4 == 0) && std::ranges::all_of(std::array{0x44, 0x48, 0x50, 0x54, 0x58}, [&](int field) {
								  return word(record + static_cast<std::size_t>(field)) % 4 == 0;
							  });
				}
			}
			if (after && aligned && after->scripts.size() == before->scripts.size() + 1 && after->scripts.back().name == formats::nameHash("grown_one") &&
				after->scripts.back().blocks.size() == before->scripts.front().blocks.size() && after->scripts.front().name == before->scripts.front().name) {
				++counts["ZANM grown, as the engine reads it"];
			} else {
				std::printf("%s %s: ZANM grown is not read so%s%s\n", file.path.c_str(), entry.name.c_str(), told.all().empty() ? "" : ": ",
							told.all().empty() ? "" : told.all().front().text.c_str());
				++counts["not grown"];
			}
		}
	}
	for (const auto &[what, count] : counts) {
		std::printf("%s: %d\n", what.c_str(), count);
	}
	return counts["not read"] + counts["not the same"] + counts["not the same through source"] == 0 ? 0 : 1;
}
