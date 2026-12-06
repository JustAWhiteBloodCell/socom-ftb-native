// The tool of the mission language: decompiles the scripts of a mission of your disc into sources, checks and compiles them into a
// set of overrides, and plays one. docs/design/mission-dsl.md, section 5.
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <set>
#include <fstream>
#include <sstream>
#include <tuple>

#include "cache/sha256.h"
#include "dsl/known.h"
#include "dsl/actions.h"
#include "dsl/aimm.h"
#include "dsl/characters.h"
#include "dsl/universe.h"
#include "dsl/msnd.h"
#include "dsl/project.h"
#include "dsl/scripts.h"
#include "dsl/texts.h"
#include "dsl/variables.h"
#include "dsl/zrdr.h"
#include "formats/names.h"
#include "formats/zdb.h"
#include "overrides/open.h"
#include "overrides/parsed.h"
#include "overrides/tables.h"
#include "user/directories.h"

using namespace socom;
namespace fs = std::filesystem;

namespace {

const char *const kUsage =
	"usage: socom_mission names IMAGE [--guesses FILE]\n"
	"       socom_mission decompile IMAGE FOLDER [--into DIR]\n"
	"       socom_mission check IMAGE FILE\n"
	"       socom_mission compile IMAGE FILE [--overrides DIR]\n"
	"       socom_mission play IMAGE FILE [OPTIONS OF socom_play]...\n"
	"  names finds the true names of the scripts' symbols, variables and what characters carry among the strings of the disc, into the cache, where\n"
	"  decompile reads them; with --guesses, the names of FILE (one a line, as tools/re/name_clips.py writes them) whose CRC-32 is such a hash\n"
	"  that the disc does not name go into guessed.names beside them. decompile names by your labels first (mine.names in the data\n"
	"  directory, lines `symbol #7A3F1C22 crane label`), then the disc's names, then the guessed ones. FOLDER is a mission's directory on the disc, as MOUNTAIN_SP: decompile writes a source for each\n"
	"  entry of scripts, starting values, missions, maps, actions, lights and fog, characters and settings (ZRDR) there into missions in the data directory (on Linux ~/.local/share/socom-me/missions), and leaves one\n"
	"  that is there as it is. compile writes the set mission-DIRECTORY-NAME of the overrides, of the source's directory and\n"
	"  its name without .mission; play compiles it apart and starts socom_play with it alone. Nothing is written into a git\n"
	"  work tree.\n";

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

struct Disc {
	std::unique_ptr<vfs::Tree> tree;
	std::string id;
};

std::expected<Disc, std::string> openDisc(const std::string &image) {
	auto opened = overrides::open(image, overrides::Choice{.off = true});
	if (!opened) {
		return std::unexpected(opened.error().message);
	}
	return Disc{std::move(opened->tree), opened->disc};
}

// The entries of a type in a file of the disc.
struct Found {
	vfs::Entry file;
	formats::ZdbEntry entry;
	std::vector<std::byte> data;
};

std::expected<std::vector<Found>, std::string> entriesOf(vfs::Tree &tree, const vfs::Entry &file, std::string_view type);

// The names of the regions of the maps (AIMm) of an archive, which a source of its mission (MSNd) says regions by; none where two
// maps give one name.
std::map<std::uint32_t, std::string> regionsOf(vfs::Tree &tree, const vfs::Entry &file) {
	std::map<std::uint32_t, std::string> out;
	const auto maps = entriesOf(tree, file, "AIMm");
	for (const Found &one : maps ? *maps : std::vector<Found>{}) {
		if (const auto aimm = dsl::readAimm(one.data)) {
			for (const auto &[number, name] : dsl::regionNames(*aimm)) {
				out.emplace(number, name);
			}
		}
	}
	return out;
}

std::expected<std::vector<Found>, std::string> entriesOf(vfs::Tree &tree, const vfs::Entry &file, std::string_view type) {
	formats::FileSource source(tree, file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(file.path + ": " + zdb.error().message);
	}
	std::vector<Found> out;
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == type && !entry.dependency) {
			auto data = zdb->load(entry);
			if (!data) {
				return std::unexpected(file.path + ": " + data.error().message);
			}
			out.push_back({file, entry, std::move(*data)});
		}
	}
	return out;
}

// docs/design/mission-dsl.md section 4: what a tool finds goes into the cache, your labels into the data directory.
std::optional<fs::path> namesFile(const std::string &disc, const char *name = "disc.names") {
	const auto cache = user::cacheDirectory();
	return cache ? std::optional(*cache / "names" / disc / name) : std::nullopt;
}

std::optional<fs::path> labelsFile(const std::string &disc) {
	const auto data = user::dataDirectory();
	return data ? std::optional(*data / "names" / disc / "mine.names") : std::nullopt;
}

int names(const std::string &image, const std::optional<fs::path> &guesses) {
	auto disc = openDisc(image);
	if (!disc) {
		return fail(disc.error());
	}
	const auto file = namesFile(disc->id);
	if (!file) {
		return fail("no cache directory for the names");
	}
	if (dsl::inWorkTree(*file)) {
		return fail(file->string() + " is in a git work tree, where what is found on a disc may not go");
	}
	// The symbols of all scripts are what is looked for.
	std::set<std::uint32_t> wanted;
	for (const auto &[key, entry] : disc->tree->entries()) {
		if (entry.directory || !key.ends_with(".zdb")) {
			continue;
		}
		const auto found = entriesOf(*disc->tree, entry, "ZANM");
		for (const Found &one : found ? *found : std::vector<Found>{}) {
			if (const auto zanm = dsl::readZanm(one.data)) {
				wanted.insert(zanm->symbols.begin(), zanm->symbols.end());
			}
		}
		// And the variables of missions and of starting values.
		const auto missions = entriesOf(*disc->tree, entry, "MSNd");
		for (const Found &one : missions ? *missions : std::vector<Found>{}) {
			if (const auto msnd = dsl::readMsnd(one.data)) {
				const auto hashes = dsl::hashesOf(*msnd);
				wanted.insert(hashes.begin(), hashes.end());
			}
		}
		const auto people = entriesOf(*disc->tree, entry, "CHAR");
		for (const Found &one : people ? *people : std::vector<Found>{}) {
			if (const auto read = dsl::readCharacters(one.data)) {
				const auto carried = dsl::carriedOf(*read);
				wanted.insert(carried.begin(), carried.end());
			}
		}
		const auto values = entriesOf(*disc->tree, entry, "VALV");
		for (const Found &one : values ? *values : std::vector<Found>{}) {
			for (std::size_t at = 0; at + 8 <= one.data.size(); at += 8) {
				wanted.insert(static_cast<std::uint32_t>(one.data[at]) | static_cast<std::uint32_t>(one.data[at + 1]) << 8 | static_cast<std::uint32_t>(one.data[at + 2]) << 16 |
							  static_cast<std::uint32_t>(one.data[at + 3]) << 24);
			}
		}
	}
	dsl::NameFinder finder(wanted);
	std::vector<std::byte> chunk(std::size_t{1} << 20);
	for (const auto &[key, entry] : disc->tree->entries()) {
		if (entry.directory) {
			continue;
		}
		for (std::uint64_t at = 0; at < entry.size; at += chunk.size()) {
			const auto part = std::span(chunk).first(static_cast<std::size_t>(std::min<std::uint64_t>(chunk.size(), entry.size - at)));
			if (auto done = disc->tree->read(entry, at, part); !done) {
				return fail(entry.path + ": " + done.error().message);
			}
			finder.feed(part);
		}
		finder.end();
	}
	std::error_code error;
	fs::create_directories(file->parent_path(), error);
	std::ofstream(*file, std::ios::binary) << dsl::writeNames(disc->id, finder.found());
	std::printf("%s: %zu of %zu symbols named, %zu of them usable in sources\n", file->string().c_str(), finder.found().size(), wanted.size(), dsl::usable(finder.found()).size());
	if (guesses) {
		std::ifstream in(*guesses, std::ios::binary);
		if (!in) {
			return fail(guesses->string() + ": cannot be read");
		}
		std::map<std::uint32_t, std::set<std::string>> guessed;
		for (std::string line; std::getline(in, line);) {
			while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
				line.pop_back();
			}
			if (const std::uint32_t hash = formats::nameHash(line); !line.empty() && wanted.contains(hash) && !finder.found().contains(hash)) {
				guessed[hash].insert(line);
			}
		}
		const auto target = namesFile(disc->id, "guessed.names");
		std::ofstream(*target, std::ios::binary) << dsl::writeGuesses(disc->id, guessed);
		std::printf("%s: %zu more symbols named by a guess\n", target->string().c_str(), guessed.size());
	}
	return 0;
}

int decompile(const std::string &image, const std::string &folder, std::optional<fs::path> into) {
	auto disc = openDisc(image);
	if (!disc) {
		return fail(disc.error());
	}
	const std::string base = "PSP_GAME/USRDIR/RUN/" + folder;
	const vfs::Entry *directory = disc->tree->find(base);
	if (directory == nullptr || !directory->directory) {
		return fail(base + ": no such directory on the disc");
	}
	if (!into) {
		const auto data = user::dataDirectory();
		if (!data) {
			return fail("no data directory: name one with --into");
		}
		into = *data / "missions" / disc->id / directory->path.substr(directory->path.rfind('/') + 1);
	}
	if (dsl::inWorkTree(*into)) {
		return fail(into->string() + " is in a git work tree, where what is made from a disc may not go");
	}
	std::error_code error;
	fs::create_directories(*into, error);
	// Yours first, then the disc's, then the guessed ones; one that is not there names nothing.
	std::map<std::uint32_t, std::string> mine, onDisc, guessed;
	for (const auto &[file, target, labels, remedy] : {std::tuple{labelsFile(disc->id), &mine, true, "mend it"}, std::tuple{namesFile(disc->id), &onDisc, false, "make it anew with socom_mission names"},
													  std::tuple{namesFile(disc->id, "guessed.names"), &guessed, false, "make it anew with socom_mission names --guesses"}}) {
		if (file && fs::exists(*file, error)) {
			auto read = dsl::readNames(*file, disc->id, labels);
			if (!read) {
				return fail(read.error() + ": " + remedy);
			}
			*target = std::move(*read);
		}
	}
	const auto known = dsl::merged({&mine, &onDisc, &guessed});
	int written = 0, kept = 0;
	for (const auto &[key, file] : disc->tree->entries()) {
		if (file.directory || !key.starts_with(vfs::keyOf(base) + "/") || !key.ends_with(".zdb") || key.substr(base.size() + 1).contains('/')) {
			continue;
		}
		const auto settings = entriesOf(*disc->tree, file, "ZRDR");
		if (!settings) {
			return fail(settings.error());
		}
		for (const Found &one : *settings) {
			const auto read = dsl::readZrdr(one.data);
			if (!read) {
				return fail(file.path + " " + one.entry.name + ": " + read.error());
			}
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "ZRDR") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "ZRDR", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompileZrdr(*read, disc->id, directory->path, pin);
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto people = entriesOf(*disc->tree, file, "CHAR");
		if (!people) {
			return fail(people.error());
		}
		for (const Found &one : *people) {
			const auto read = dsl::readCharacters(one.data);
			if (!read) {
				return fail(file.path + " " + one.entry.name + ": " + read.error());
			}
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "CHAR") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "CHAR", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompileCharacters(*read, disc->id, directory->path, pin, known);
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto universes = entriesOf(*disc->tree, file, "UNIV");
		if (!universes) {
			return fail(universes.error());
		}
		for (const Found &one : *universes) {
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "UNIV") + ".mission");
			const dsl::Pin pin{name, one.entry.name, "UNIV", cache::toHex(cache::sha256(one.data))};
			const auto text = dsl::decompileUniverse(one.data, disc->id, directory->path, pin);
			if (!text) {
				return fail(file.path + " " + one.entry.name + ": " + text.error());
			}
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			std::ofstream(target, std::ios::binary) << *text;
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto actions = entriesOf(*disc->tree, file, "ACTN");
		if (!actions) {
			return fail(actions.error());
		}
		for (const Found &one : *actions) {
			const auto read = dsl::readActions(one.data);
			if (!read) {
				return fail(file.path + " " + one.entry.name + ": " + read.error());
			}
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "ACTN") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "ACTN", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompileActions(*read, disc->id, directory->path, pin);
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto maps = entriesOf(*disc->tree, file, "AIMm");
		if (!maps) {
			return fail(maps.error());
		}
		for (const Found &one : *maps) {
			const auto aimm = dsl::readAimm(one.data);
			if (!aimm) {
				continue;  // of another form, which nothing reads
			}
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "AIMm") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "AIMm", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompileAimm(*aimm, disc->id, directory->path, pin);
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto missions = entriesOf(*disc->tree, file, "MSNd");
		if (!missions) {
			return fail(missions.error());
		}
		for (const Found &one : *missions) {
			const auto msnd = dsl::readMsnd(one.data);
			if (!msnd) {
				return fail(file.path + " " + one.entry.name + ": " + msnd.error());
			}
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "MSNd") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "MSNd", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompileMsnd(*msnd, disc->id, directory->path, pin, known, regionsOf(*disc->tree, file));
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto values = entriesOf(*disc->tree, file, "VALV");
		if (!values) {
			return fail(values.error());
		}
		for (const Found &one : *values) {
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "VALV") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "VALV", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompileVariables(one.data, disc->id, directory->path, pin, known);
			std::printf("%s\n", target.string().c_str());
			++written;
		}
		const auto found = entriesOf(*disc->tree, file, "ZANM");
		if (!found) {
			return fail(found.error());
		}
		for (const Found &one : *found) {
			const auto zanm = dsl::readZanm(one.data);
			if (!zanm) {
				return fail(file.path + " " + one.entry.name + ": " + zanm.error().what);
			}
			if (zanm->scripts.empty()) {
				continue;
			}
			const std::string name = file.path.substr(file.path.rfind('/') + 1);
			const fs::path target = *into / (name.substr(0, name.rfind('.')) + "-" + dsl::entryFile(one.entry.name, "ZANM") + ".mission");
			if (fs::exists(target, error)) {
				std::printf("kept, as it is there: %s\n", target.string().c_str());
				++kept;
				continue;
			}
			const dsl::Pin pin{name, one.entry.name, "ZANM", cache::toHex(cache::sha256(one.data))};
			std::ofstream(target, std::ios::binary) << dsl::decompile(*zanm, disc->id, directory->path, pin, known);
			std::printf("%s\n", target.string().c_str());
			++written;
		}
	}
	std::printf("%d written, %d kept\n", written, kept);
	return 0;
}

void tell(const dsl::Messages &messages, const dsl::Mission &mission) {
	for (const dsl::Message &message : messages.all()) {
		std::fputs(dsl::describe(message, mission).c_str(), stderr);
	}
	if (messages.errors() > dsl::Messages::kMostErrors) {
		std::fprintf(stderr, "and %zu errors more\n", messages.errors() - dsl::Messages::kMostErrors);
	}
}

// A source compiled on its base: the set it makes, or nothing, when what is wrong has been told.
std::optional<dsl::Set> build(const std::string &image, const fs::path &file) {
	auto disc = openDisc(image);
	if (!disc) {
		std::fprintf(stderr, "%s\n", disc.error().c_str());
		return std::nullopt;
	}
	dsl::Messages messages;
	const dsl::Mission mission = dsl::read(file, messages);
	const bool pinned = dsl::ofAnEntry(mission);
	const auto origin = messages.failed() ? std::nullopt : dsl::originOf(mission, messages, pinned);
	std::optional<dsl::Set> out;
	if (origin && !pinned) {
		out = dsl::Set{};
	}
	if (origin && pinned) {
		const vfs::Entry *archive = disc->tree->find(origin->base + "/" + origin->pin.file);
		const auto found = archive == nullptr ? std::unexpected(origin->base + "/" + origin->pin.file + ": not on the disc") : entriesOf(*disc->tree, *archive, origin->pin.type);
		const auto one = found ? std::ranges::find(*found, origin->pin.entry, [](const Found &f) { return f.entry.name; }) : std::vector<Found>::const_iterator{};
		if (origin->game != disc->id) {
			messages.error({}, "the source is of " + origin->game + ", and the disc is " + disc->id);
		} else if (!found) {
			messages.error({}, found.error());
		} else if (one == found->end()) {
			messages.error({}, origin->pin.file + " has no " + origin->pin.type + " " + origin->pin.entry);
		} else if (cache::toHex(cache::sha256(one->data)) != origin->pin.hash) {
			messages.error({}, origin->pin.file + " " + origin->pin.entry + " is not what the source was made from: another revision of the disc, or another base");
		} else if (origin->pin.type != "ZANM" && origin->pin.type != "VALV" && origin->pin.type != "MSNd" && origin->pin.type != "AIMm" && origin->pin.type != "ACTN" && origin->pin.type != "UNIV" && origin->pin.type != "CHAR" && origin->pin.type != "ZRDR") {
			messages.error({}, "only scripts (ZANM), starting values (VALV), missions (MSNd), maps (AIMm), actions (ACTN), lights and fog (UNIV), characters (CHAR) and settings (ZRDR) are compiled yet");
		} else {
			std::optional<std::vector<std::byte>> compiled;
			if (origin->pin.type == "VALV") {
				compiled = dsl::compileVariables(mission, messages);
			} else if (origin->pin.type == "ZRDR") {
				if (const auto read = dsl::compileZrdr(mission, messages)) {
					compiled = dsl::writeZrdr(*read);
				}
			} else if (origin->pin.type == "CHAR") {
				if (const auto read = dsl::compileCharacters(mission, messages)) {
					compiled = dsl::writeCharacters(*read);
				}
			} else if (origin->pin.type == "UNIV") {
				compiled = dsl::compileUniverse(mission, one->data, messages);
			} else if (origin->pin.type == "ACTN") {
				if (const auto read = dsl::compileActions(mission, messages)) {
					compiled = dsl::writeActions(*read);
				}
			} else if (origin->pin.type == "AIMm") {
				if (const auto aimm = dsl::compileAimm(mission, messages)) {
					auto bytes = dsl::writeAimm(*aimm);
					if (!bytes) {
						messages.error({}, bytes.error());
					} else {
						compiled = std::move(*bytes);
					}
				}
			} else if (origin->pin.type == "MSNd") {
				if (const auto msnd = dsl::compileMsnd(mission, messages, regionsOf(*disc->tree, *archive))) {
					compiled = dsl::writeMsnd(*msnd);
				}
			} else if (const auto base = dsl::readZanm(one->data); !base) {
				messages.error({}, base.error().what);
			} else if (const auto scripts = dsl::compile(mission, *base, messages)) {
				compiled = dsl::writeZanm(*scripts);
			}
			if (compiled) {
				std::vector<std::byte> bytes = std::move(*compiled);
				// Last, the engine's own readers read what was compiled.
				if (auto read = overrides::parse(origin->pin.type, bytes); !read) {
					messages.error({}, "what was compiled is not read by the engine: " + read.error());
				} else {
					std::ostringstream compiledText;
					compiledText << "socom_mission " << dsl::kToolVersion << "\nsource " << file.filename().string() << " " << cache::toHex(cache::sha256(std::as_bytes(std::span(mission.texts.front())))) << "\npin "
								 << origin->pin.file << " " << origin->pin.entry << " " << origin->pin.type << " " << origin->pin.hash << "\n";
					out = dsl::Set{{{origin->base + "/" + origin->pin.file + "/" + dsl::entryFile(origin->pin.entry, origin->pin.type), std::move(bytes)}}, compiledText.str()};
				}
			}
		}
	}
	// Texts go into the table of texts by key, beside whatever else it is given.
	if (const auto texts = dsl::textsOf(mission, messages); out && !texts.empty() && !messages.failed()) {
		const std::string states = "PSP_GAME/USRDIR/RUN/STATES.ZDB";
		const vfs::Entry *archive = disc->tree->find(states);
		const auto tables = archive == nullptr ? std::unexpected(states + ": not on the disc") : entriesOf(*disc->tree, *archive, "LOCZ");
		if (!tables || tables->size() != 1) {
			messages.error({}, !tables ? tables.error() : states + " has not one table of texts");
		} else {
			std::map<std::uint32_t, std::string> keys(texts.begin(), texts.end());
			const auto made = overrides::putKeys("LOCZ", tables->front().data, keys);
			const auto read = made ? overrides::parse("LOCZ", *made) : std::unexpected(made.error());
			if (!read) {
				messages.error({}, "the texts do not go into the table: " + read.error());
			}
			for (const auto &[key, text] : texts) {
				std::array<char, 16> name{};
				std::snprintf(name.data(), name.size(), "%08X.txt", key);
				std::vector<std::byte> bytes;
				std::ranges::transform(text, std::back_inserter(bytes), [](char c) { return static_cast<std::byte>(c); });
				out->files.emplace(states + "/" + dsl::entryFile(tables->front().entry.name, "LOCZ") + "/" + name.data(), std::move(bytes));
			}
		}
	}
	if (out && out->compiled.empty()) {
		out->compiled = "socom_mission " + std::to_string(dsl::kToolVersion) + "\nsource " + file.filename().string() + "\n";
	}
	tell(messages, mission);
	return messages.failed() ? std::nullopt : out;
}

// By the directory that the source is in too, as each mission's directory has sources of the same names.
std::string setName(const fs::path &file) { return "mission-" + fs::absolute(file).parent_path().filename().string() + "-" + file.stem().string(); }

int compile(const std::string &image, const fs::path &file, std::optional<fs::path> folder) {
	const auto set = build(image, file);
	if (!set) {
		return 1;
	}
	auto disc = openDisc(image);
	if (!folder) {
		const auto usual = overrides::userDirectory();
		if (!usual) {
			return fail("no data directory: name one with --overrides");
		}
		folder = *usual;
	}
	const fs::path into = *folder / disc->id;
	if (auto done = dsl::writeSet(into, setName(file), *set); !done) {
		return fail(done.error());
	}
	std::printf("%s\n", (into / setName(file)).string().c_str());
	return 0;
}

int play(const std::string &image, const fs::path &file, const std::vector<std::string> &options) {
	const auto set = build(image, file);
	const auto cache = user::cacheDirectory();
	if (!set) {
		return 1;
	}
	if (!cache) {
		return fail("no cache directory to compile into for playing");
	}
	auto disc = openDisc(image);
	// Apart from your own overrides, so that it is played alone.
	const fs::path folder = *cache / "play";
	std::error_code error;
	fs::remove_all(folder / disc->id, error);
	if (auto done = dsl::writeSet(folder / disc->id, setName(file), *set); !done) {
		return fail(done.error());
	}
	std::string level;
	if (std::ifstream in(file); in) {
		std::string line;
		while (std::getline(in, line)) {
			if (line.starts_with("base \"")) {
				level = line.substr(6, line.find('"', 6) - 6);
				level = level.substr(level.rfind('/') + 1);
				break;
			}
		}
	}
	const char *base = SDL_GetBasePath();
	std::string program = std::string(base != nullptr ? base : "") + "socom_play";
#ifdef _WIN32
	program += ".exe";
#endif
	std::vector<std::string> words{program, image, level, "--overrides", folder.string(), "--strict-overrides"};
	words.insert(words.end(), options.begin(), options.end());
	std::vector<const char *> pointers;
	for (const std::string &word : words) {
		pointers.push_back(word.c_str());
	}
	pointers.push_back(nullptr);
	SDL_Process *process = SDL_CreateProcess(pointers.data(), false);
	if (process == nullptr) {
		return fail("cannot run " + program + ": " + SDL_GetError());
	}
	int status = 1;
	SDL_WaitProcess(process, true, &status);
	SDL_DestroyProcess(process);
	return status;
}

}  // namespace

int main(int argc, char **argv) {
	const std::vector<std::string> args(argv + 1, argv + argc);
	if (args.size() == 2 && args[0] == "names") {
		return names(args[1], std::nullopt);
	}
	if (args.size() == 4 && args[0] == "names" && args[2] == "--guesses") {
		return names(args[1], fs::path(args[3]));
	}
	if (args.size() >= 3 && args[0] == "decompile") {
		std::optional<fs::path> into;
		if (args.size() == 5 && args[3] == "--into") {
			into = args[4];
		} else if (args.size() != 3) {
			return fail(kUsage);
		}
		return decompile(args[1], args[2], into);
	}
	if (args.size() == 3 && args[0] == "check") {
		return build(args[1], args[2]) ? 0 : 1;
	}
	if (args.size() >= 3 && args[0] == "compile") {
		std::optional<fs::path> folder;
		if (args.size() == 5 && args[3] == "--overrides") {
			folder = args[4];
		} else if (args.size() != 3) {
			return fail(kUsage);
		}
		return compile(args[1], args[2], folder);
	}
	if (args.size() >= 3 && args[0] == "play") {
		return play(args[1], args[2], std::vector<std::string>(args.begin() + 3, args.end()));
	}
	return fail(kUsage);
}
