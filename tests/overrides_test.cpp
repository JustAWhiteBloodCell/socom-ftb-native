#ifndef _WIN32
#include <sys/stat.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <random>

#include <zlib.h>

#include "dsl/minl.h"
#include "formats/texts.h"
#include "formats/zar.h"
#include "formats/zdb.h"
#include "overrides/open.h"

using namespace socom;
namespace fs = std::filesystem;
using overrides::Overlay;
using overrides::Row;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

// A directory that goes with the test.
class Scratch {
public:
	Scratch() {
		std::random_device chance;
		do {
			path_ = fs::temp_directory_path() / ("socom-overrides-" + std::to_string(chance()));
		} while (!fs::create_directory(path_));
	}
	Scratch(const Scratch &) = delete;
	Scratch &operator=(const Scratch &) = delete;
	~Scratch() {
		std::error_code ignored;
		fs::remove_all(path_, ignored);
	}
	const fs::path &path() const { return path_; }
	void write(const std::string &where, const std::string &text) const {
		fs::create_directories((path_ / where).parent_path());
		std::ofstream(path_ / where, std::ios::binary) << text;
	}

private:
	fs::path path_;
};

class MemoryTree final : public vfs::Tree {
public:
	void add(const std::string &path, const std::string &text) {
		for (std::size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1)) {
			entries_[vfs::keyOf(path.substr(0, slash))] = {path.substr(0, slash), true, 0, 0};
		}
		entries_[vfs::keyOf(path)] = {path, false, 0, text.size()};
		texts_[path] = text;
	}
	const vfs::Entries &entries() const override { return entries_; }
	std::expected<void, vfs::Error> read(const vfs::Entry &file, std::uint64_t offset, std::span<std::byte> out) override {
		const std::string &text = texts_.at(file.path);
		std::ranges::transform(text.substr(offset, out.size()), out.begin(), [](char c) { return static_cast<std::byte>(c); });
		return {};
	}

private:
	vfs::Entries entries_;
	std::map<std::string, std::string> texts_;
};

// On Windows only for those who may make them.
bool linksWork() {
	const Scratch scratch;
	std::error_code error;
	fs::create_symlink(scratch.path() / "none", scratch.path() / "link", error);
	return !error;
}

std::unique_ptr<vfs::Tree> disc() {
	auto out = std::make_unique<MemoryTree>();
	out->add("UMD_DATA.BIN", "TEST-00001|rest");
	out->add("GAME/RUN/A.BIN", "disc a");
	out->add("GAME/RUN/B.BIN", "disc b");
	return out;
}

Overlay over(const Scratch &scratch) {
	auto folder = overrides::readFolder(scratch.path());
	check(folder.has_value(), "the folder is read");
	return Overlay::over(disc(), folder ? std::move(*folder) : overrides::Folder{});
}

std::string textOf(Overlay &overlay, const std::string &path) {
	const vfs::Entry *file = overlay.find(path);
	if (file == nullptr) {
		return "none";
	}
	std::vector<std::byte> bytes(file->size);
	if (auto done = overlay.read(*file, 0, bytes); !done) {
		return "error: " + done.error().message;
	}
	std::string out;
	std::ranges::transform(bytes, std::back_inserter(out), [](std::byte b) { return static_cast<char>(b); });
	return out;
}

bool has(const Overlay &overlay, Row::What what, const std::string &set, const std::string &path = {}) {
	return std::ranges::any_of(overlay.rows(), [&](const Row &row) { return row.what == what && row.set == set && row.path == path; });
}

void replacing() {
	Scratch scratch;
	{
		Overlay none = over(scratch);
		check(textOf(none, "game/run/a.bin") == "disc a" && none.rows().empty() && none.fingerprint() == cache::Digest{}, "nothing without sets");
	}
	scratch.write("10-first/game/Run/a.bin", "mine");
	scratch.write("10-first/game/Run/New/C.BIN", "added");
	scratch.write("10-first/_notes.txt", "not an override");
	scratch.write("10-first/UMD_DATA.BIN", "TEST-99999|");
	scratch.write("_off/GAME/RUN/B.BIN", "off");
	Overlay one = over(scratch);
	check(textOf(one, "GAME/RUN/A.BIN") == "mine" && textOf(one, "GAME/RUN/B.BIN") == "disc b", "a file is replaced, whatever its case, and no other");
	check(one.find("GAME/RUN/A.BIN")->path == "GAME/RUN/A.BIN", "it is spelled as the disc does");
	check(textOf(one, "GAME/RUN/NEW/C.BIN") == "added" && one.find("game/run/new/c.bin")->path == "GAME/RUN/New/C.BIN", "a file is added, in a new directory");
	check(one.find("game/run/new") != nullptr && one.find("game/run/new")->directory, "which is in the tree");
	check(textOf(one, "UMD_DATA.BIN") == "TEST-00001|rest" && has(one, Row::What::Unused, "10-first", "UMD_DATA.BIN"), "the disc's ID is the disc's");
	check(one.find("_notes.txt") == nullptr && one.rows().size() == 4, "names with _ are no overrides");
	check(has(one, Row::What::Replaced, "10-first", "GAME/RUN/A.BIN") && has(one, Row::What::Added, "10-first", "GAME/RUN/New/C.BIN") && has(one, Row::What::Off, "_off"), "rows");

	scratch.write("20-second/GAME/RUN/A.BIN", "later");
	Overlay two = over(scratch);
	check(textOf(two, "GAME/RUN/A.BIN") == "later" && has(two, Row::What::Shadowed, "10-first", "GAME/RUN/A.BIN") && has(two, Row::What::Replaced, "20-second", "GAME/RUN/A.BIN"), "the later set wins");
	check(one.fingerprint() != two.fingerprint(), "other content, another fingerprint");
	fs::rename(scratch.path() / "20-second", scratch.path() / "30-renamed");
	check(over(scratch).fingerprint() == two.fingerprint(), "the name of a set does not count");
}

void refusing() {
	const auto refused = [](const std::string &what, const std::function<void(const Scratch &)> &make) {
		Scratch scratch;
		scratch.write("bad/GAME/RUN/A.BIN", "bad");
		scratch.write("good/GAME/RUN/B.BIN", "good");
		make(scratch);
		Overlay overlay = over(scratch);
		check(has(overlay, Row::What::Refused, "bad") && textOf(overlay, "GAME/RUN/A.BIN") == "disc a", what + " refuses the whole set");
		check(textOf(overlay, "GAME/RUN/B.BIN") == "good", what + " leaves the others");
	};
	if (linksWork()) {
		refused("a link to a file", [](const Scratch &s) { fs::create_symlink(s.path() / "good/GAME/RUN/B.BIN", s.path() / "bad/GAME/LINK"); });
		refused("a link to a directory", [](const Scratch &s) { fs::create_directory_symlink(s.path() / "good", s.path() / "bad/GAME/LINK"); });
	}
#ifdef _WIN32
	// Which need no rights.
	refused("a junction", [](const Scratch &s) {
		check(std::system(("cmd /c mklink /J \"" + (s.path() / "bad/GAME/LINK").make_preferred().string() + "\" \"" + (s.path() / "good").make_preferred().string() + "\" >nul").c_str()) == 0, "junction made");
	});
#else
	refused("a pipe", [](const Scratch &s) { check(::mkfifo((s.path() / "bad/GAME/PIPE").c_str(), 0600) == 0, "pipe made"); });
	refused("a backslash", [](const Scratch &s) { s.write("bad/GAME/RUN/x\\y", "x"); });
#endif
	// Where names that differ by case are the same file, as on most Macs, nothing can be there twice.
	const Scratch names;
	names.write("a", "");
	if (!fs::exists(names.path() / "A")) {
		refused("a name twice", [](const Scratch &s) { s.write("bad/GAME/RUN/a.bin", "again"); });
		refused("a directory twice", [](const Scratch &s) { s.write("bad/game/OTHER.BIN", "again"); });
	}
	refused("a name no disc has", [](const Scratch &s) { s.write("bad/GAME/RUN/\xC3\xA4.BIN", "x"); });
	refused("a file over a directory", [](const Scratch &s) {
		fs::remove_all(s.path() / "bad/GAME/RUN");
		s.write("bad/GAME/RUN", "x");
	});
	refused("an entry of an archive that is no ZDB", [](const Scratch &s) { s.write("bad/GAME/RUN/B.BIN/ONE.AAAA", "x"); });

	Scratch scratch;
	const bool links = linksWork();
	if (links) {
		fs::create_directory_symlink(fs::temp_directory_path(), scratch.path() / "link");
	}
	scratch.write("file", "x");
	const Overlay overlay = over(scratch);
	check((!links || has(overlay, Row::What::Refused, "link")) && has(overlay, Row::What::Refused, "file"), "a set is a directory");
}

void limits() {
	Scratch scratch;
	scratch.write("set/GAME/A", "12345");
	scratch.write("set/GAME/B", "12345");
	const auto problem = [&](const overrides::Limits &limits) {
		const auto folder = overrides::readFolder(scratch.path(), limits);
		return folder && folder->sets.size() == 1 && folder->sets[0].refused.has_value() && folder->sets[0].items.empty();
	};
	overrides::Limits most{.files = 3, .depth = 2, .fileBytes = 5, .allBytes = 10};
	check(!problem(most), "a set just within the limits");
	check(problem({2, 2, 5, 10}), "number of files");
	check(problem({3, 1, 5, 10}), "depth");
	check(problem({3, 2, 4, 10}), "size of a file");
	check(problem({3, 2, 5, 9}), "size in all");
	check(overrides::readFolder(scratch.path() / "none")->sets.empty(), "no folder, no sets");
	check(!overrides::readFolder(scratch.path() / "set/GAME/A"), "a file is no folder");
}

void changing() {
	Scratch scratch;
	scratch.write("set/GAME/RUN/A.BIN", "before");
	Overlay overlay = over(scratch);
	const vfs::Entry file = *overlay.find("GAME/RUN/A.BIN");
	std::vector<std::byte> bytes(3);
	check(overlay.read(file, 3, bytes) && bytes[0] == std::byte{'o'}, "a part is read");
	check(!overlay.read(file, 4, bytes) && !overlay.read(file, ~std::uint64_t{0}, bytes), "not beyond the end");
	fs::remove(scratch.path() / "set/GAME/RUN/A.BIN");
	check(!overlay.read(file, 0, bytes), "a file that is gone");
	if (linksWork()) {
		scratch.write("elsewhere", "before");
		fs::create_symlink(scratch.path() / "elsewhere", scratch.path() / "set/GAME/RUN/A.BIN");
		check(!overlay.read(file, 0, bytes), "a link in its place");
		fs::remove(scratch.path() / "set/GAME/RUN/A.BIN");
	}
	scratch.write("set/GAME/RUN/A.BIN", "after it all");
	check(!overlay.read(file, 0, bytes), "another file in its place");
}

void id() {
	auto tree = disc();
	check(vfs::discId(*tree) == "TEST-00001", "the disc's ID");
	MemoryTree without, broken;
	broken.add("UMD_DATA.BIN", "no end");
	check(!vfs::discId(without) && !vfs::discId(broken), "no ID");
}

void opening() {
	Scratch scratch;
	scratch.write("TEST-00001/a/GAME/RUN/A.BIN", "mine");
	scratch.write("TEST-00001/_off/GAME/RUN/B.BIN", "off");
	const overrides::Choice asked{.directory = scratch.path()};
	const auto usual = std::optional(scratch.path());
	const auto sizeOf = [](const overrides::Opened &opened) { return opened.tree->find("GAME/RUN/A.BIN")->size; };
	const auto mine = overrides::open(disc(), {}, usual), also = overrides::open(disc(), asked, std::nullopt);
	check(mine && also && sizeOf(*mine) == 4 && sizeOf(*also) == 4 && mine->fingerprint == also->fingerprint && mine->fingerprint != cache::Digest{}, "the usual folder, and one that is asked for");
	check(mine && mine->disc == "TEST-00001" && overrides::setsOf(*mine) == "a" && overrides::describe(*mine).size() == 3, "what is told");
	for (const auto &[choice, where] : {std::pair{overrides::Choice{.off = true}, usual}, std::pair{overrides::Choice{}, decltype(usual){}}}) {
		const auto alone = overrides::open(disc(), choice, where);
		check(alone && sizeOf(*alone) == 6 && alone->fingerprint == cache::Digest{} && overrides::describe(*alone).empty() && overrides::setsOf(*alone).empty(), "the disc alone");
	}
	check(overrides::open(disc(), {}, scratch.path() / "none").has_value(), "the usual folder need not be there");
	check(!overrides::open(disc(), {.directory = scratch.path() / "none"}, usual), "one that is asked for has to be");
	// A set that has a directory where the disc has a file.
	scratch.write("TEST-00001/a/GAME/RUN/B.BIN/ONE.AAAA", "x");
	const auto kept = overrides::open(disc(), {}, usual);
	check(kept && sizeOf(*kept) == 6 && overrides::setsOf(*kept).empty() && overrides::describe(*kept).size() == 3, "a refused set is told, and the disc stays");
	check(!overrides::open(disc(), {.strict = true}, usual), "strictly, it ends");
	overrides::Opened many;
	for (int i = 0; i < 100; ++i) {
		many.rows.push_back({Row::What::Added, "a long name " + std::to_string(i), "A", {}});
	}
	check(overrides::setsOf(many) == "100 sets of overrides", "many sets are counted");
}

void options() {
	const auto parsed = [](std::vector<std::string> words) {
		std::vector<char *> argv;
		for (std::string &word : words) {
			argv.push_back(word.data());
		}
		std::optional<overrides::Choice> out(std::in_place);
		for (int i = 0; out && i < static_cast<int>(argv.size()); ++i) {
			if (!overrides::take(*out, static_cast<int>(argv.size()), argv.data(), i)) {
				out.reset();
			}
		}
		return out;
	};
	for (const std::vector<std::string> &words : {std::vector<std::string>{}, {"--overrides", "/some where"}, {"--no-overrides"}, {"--overrides", "x", "--strict-overrides"}}) {
		const auto choice = parsed(words);
		check(choice && overrides::arguments(*choice) == words, "options as they were");
	}
	check(!parsed({"--overrides"}) && !parsed({"other"}), "what is none of them");
}

// A ZDB of entries (name, type, data), its data aligned to 64. A type DEP_ has none.
std::string zdbOf(const std::vector<std::array<std::string, 3>> &entries) {
	const auto word = [](std::string &out, std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			out[at + i] = static_cast<char>(value >> (8 * i));
		}
	};
	const std::size_t start = (0xC8 + 0x58 * entries.size() + 63) / 64 * 64;
	std::string head(start, '\0'), data;
	word(head, 0, 0xC8);
	word(head, 4, 0x58);
	word(head, 8, 7);
	word(head, 0xC, 1);
	word(head, 0x10, static_cast<std::uint32_t>(start));
	word(head, 0xC4, static_cast<std::uint32_t>(entries.size()));
	for (std::size_t i = 0; i < entries.size(); ++i) {
		const auto &[name, type, bytes] = entries[i];
		const std::size_t at = 0xC8 + 0x58 * i;
		head.replace(at, name.size(), name);
		head.replace(at + 0x40, 4, type);
		word(head, at + 0x44, 0x100 + static_cast<std::uint32_t>(type[0]));
		if (type == "DEP_") {
			word(head, at + 0x4C, 2);
			continue;
		}
		word(head, at + 0x48, static_cast<std::uint32_t>(data.size()));
		word(head, at + 0x4C, static_cast<std::uint32_t>(bytes.size()));
		word(head, at + 0x50, static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(bytes.data()), bytes.size())));
		data += bytes;
		data.resize((data.size() + 63) / 64 * 64, '\0');
	}
	word(head, 0x14, static_cast<std::uint32_t>(data.size()));
	return head + data;
}

std::unique_ptr<vfs::Tree> discWithArchive() {
	auto out = std::make_unique<MemoryTree>();
	out->add("UMD_DATA.BIN", "TEST-00001|rest");
	out->add("GAME/RUN/A.ZDB", zdbOf({{"first", "TEXT", "one"}, {"Second", "TEXT", "two"}, {"a/b", "MESH", "three"}, {"other.zdb", "DEP_", ""}}));
	out->add("GAME/RUN/TWICE.ZDB", zdbOf({{"same", "TEXT", "x"}, {"SAME", "TEXT", "y"}}));
	out->add("GAME/RUN/S.ZAR", "sounds");
	out->add("GAME/RUN/C.ZDB", "no ZDB");
	out->add("GAME/RUN/D.ZDB", zdbOf({{"island_x.src", "PART", "one"}, {"island_x.src", "UI__", "two"}, {"island_x.src", "GRID", "three"}, {"odd", "MSNd", "not one"}}));
	return out;
}

// The entries of an archive of the overlay, as name.type=data, and whether their CRCs are right.
std::vector<std::string> entriesOf(Overlay &overlay, const std::string &path) {
	std::vector<std::string> out;
	const vfs::Entry *file = overlay.find(path);
	if (file == nullptr) {
		return {"none"};
	}
	formats::FileSource source(overlay, *file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return {"error: " + zdb.error().message};
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		std::string line = entry.name + "." + std::string(entry.typeName());
		if (!entry.dependency) {
			const auto data = zdb->load(entry);
			line += data ? "=" + std::string(reinterpret_cast<const char *>(data->data()), data->size()) : " " + data.error().message;
			line += entry.offset % 64 == 0 ? "" : " unaligned";
		}
		out.push_back(line);
	}
	return out;
}

Overlay overArchive(const Scratch &scratch) {
	auto folder = overrides::readFolder(scratch.path());
	check(folder.has_value(), "the folder is read");
	return Overlay::over(discWithArchive(), folder ? std::move(*folder) : overrides::Folder{});
}

void names() {
	using overrides::EntryName;
	const auto name = [](std::string_view file) { return overrides::entryName(file); };
	check(name("first.TEXT") == EntryName{"first", {'T', 'E', 'X', 'T'}}, "NAME.TYPE");
	check(name("a%2Fb.MESH") == EntryName{"a/b", {'M', 'E', 'S', 'H'}} && name("x%5Cy.DEP_") == EntryName{"x\\y", {'D', 'E', 'P', '_'}}, "odd characters as their numbers");
	check(name("%5Fx.TEXT") == EntryName{"_x", {'T', 'E', 'X', 'T'}} && name("%2Ex.TEXT") == EntryName{".x", {'T', 'E', 'X', 'T'}}, "a first _ or dot as its number");
	check(name("name..SIZ") == EntryName{"name", {'.', 'S', 'I', 'Z'}}, "a type that begins with a dot");
	for (const char *bad : {"x.TXT", ".TEXT", "%41.TEXT", "a%2fb.TEXT", "a%2.TEXT", "a%00b.TEXT", "a b.TEXT", "a#b.TEXT", "nodot", "a%2"}) {
		check(!name(bad), std::string("not a name of an entry: ") + bad);
	}
	check(name(std::string(63, 'n') + ".TEXT").has_value() && !name(std::string(64, 'n') + ".TEXT"), "a name of 63 bytes, and not of 64");
}

void entries() {
	{
		// Entries of one name and several types, as the disc's levels have.
		Scratch alone;
		alone.write("s/GAME/RUN/D.ZDB/island_x.src.PART", "x");
		alone.write("s/GAME/RUN/D.ZDB/_archive.txt", "remove island_x.src.GRID\n");
		Overlay overlay = overArchive(alone);
		check(entriesOf(overlay, "GAME/RUN/D.ZDB") == std::vector<std::string>{"island_x.src.PART=x", "island_x.src.UI__=two", "odd.MSNd=not one"} && overlay.rows().size() == 2 &&
				  has(overlay, Row::What::Removed, "s", "GAME/RUN/D.ZDB/island_x.src.GRID") && has(overlay, Row::What::Replaced, "s", "GAME/RUN/D.ZDB/island_x.src.PART"),
			  "one name of several types");
	}
	Scratch scratch;
	scratch.write("10-first/GAME/RUN/A.ZDB/SECOND.TEXT", "mine");
	scratch.write("10-first/GAME/RUN/A.ZDB/new.TEXT", "added");
	scratch.write("10-first/GAME/RUN/A.ZDB/before.DEP_", "");
	scratch.write("10-first/GAME/RUN/A.ZDB/_archive.txt", "remove a%2Fb.MESH\r\n\nremove OTHER.zdb.DEP_\n");
	Overlay one = overArchive(scratch);
	const std::vector<std::string> made{"first.TEXT=one", "Second.TEXT=mine", "before.DEP_", "new.TEXT=added"};
	check(entriesOf(one, "game/run/a.zdb") == made, "an entry replaced in its place and spelled as before, two new at the end by name, two removed");
	check(has(one, Row::What::Replaced, "10-first", "GAME/RUN/A.ZDB/SECOND.TEXT") && has(one, Row::What::Added, "10-first", "GAME/RUN/A.ZDB/new.TEXT") &&
			  has(one, Row::What::Removed, "10-first", "GAME/RUN/A.ZDB/a%2Fb.MESH") && one.rows().size() == 5,
		  "rows of entries");
	check(one.fingerprint() != cache::Digest{}, "they count for the fingerprint");

	scratch.write("20-second/GAME/RUN/A.ZDB/first.TEXT", "later");
	scratch.write("20-second/GAME/RUN/A.ZDB/new.TEXT", "later too");
	Overlay two = overArchive(scratch);
	check(entriesOf(two, "GAME/RUN/A.ZDB") == std::vector<std::string>{"first.TEXT=later", "Second.TEXT=mine", "before.DEP_", "new.TEXT=later too"}, "a later set wins entry by entry");
	check(has(two, Row::What::Shadowed, "10-first", "GAME/RUN/A.ZDB/new.TEXT") && has(two, Row::What::Replaced, "10-first", "GAME/RUN/A.ZDB/SECOND.TEXT"), "and shadows only those");
	check(one.fingerprint() != two.fingerprint(), "another fingerprint");

	scratch.write("30-whole/GAME/RUN/A.ZDB", zdbOf({{"only", "TEXT", "whole"}}));
	Overlay three = overArchive(scratch);
	check(entriesOf(three, "GAME/RUN/A.ZDB") == std::vector<std::string>{"only.TEXT=whole"} && has(three, Row::What::Shadowed, "20-second", "GAME/RUN/A.ZDB/first.TEXT"), "a later whole file is alone");
	scratch.write("40-over/GAME/RUN/A.ZDB/more.TEXT", "on top");
	Overlay four = overArchive(scratch);
	check(entriesOf(four, "GAME/RUN/A.ZDB") == std::vector<std::string>{"only.TEXT=whole", "more.TEXT=on top"}, "and a still later directory is on top of it");

	const vfs::Entry file = *four.find("GAME/RUN/A.ZDB");
	std::vector<std::byte> all(file.size), part(150);
	check(four.read(file, 0, all) && four.read(file, 100, part) && std::ranges::equal(part, std::span(all).subspan(100, 150)), "any part is read as the whole has it");
	check(!four.read(file, file.size - 10, part), "not beyond the end");
}

void refusingEntries() {
	const auto refused = [](const std::string &what, const std::string &path, const std::string &text) {
		Scratch scratch;
		scratch.write("bad/" + path, text);
		scratch.write("bad/GAME/RUN/A.ZDB/first.TEXT", "bad");
		scratch.write("good/GAME/RUN/A.ZDB/Second.TEXT", "good");
		Overlay overlay = overArchive(scratch);
		check(has(overlay, Row::What::Refused, "bad") && entriesOf(overlay, "GAME/RUN/A.ZDB")[1] == "Second.TEXT=good" && entriesOf(overlay, "GAME/RUN/A.ZDB")[0] == "first.TEXT=one", what + " refuses the set, and the others stay");
	};
	refused("an archive with a name and type twice", "GAME/RUN/TWICE.ZDB/same.TEXT", "x");
	refused("a sound of a ZAR", "GAME/RUN/S.ZAR/one", "x");
	refused("an entry inside an entry", "GAME/RUN/A.ZDB/first.TEXT/inside", "x");
	refused("a name that is spelled otherwise", "GAME/RUN/A.ZDB/a/b.MESH", "x");
	refused("a dependency with data", "GAME/RUN/A.ZDB/new.DEP_", "x");
	refused("removing what is not there", "GAME/RUN/A.ZDB/_archive.txt", "remove none.TEXT\n");
	refused("a line that is no removal", "GAME/RUN/A.ZDB/_archive.txt", "delete first.TEXT\n");
	refused("removing what the set has", "GAME/RUN/A.ZDB/_archive.txt", "remove first.TEXT\n");
	refused("an entry of no ZDB", "GAME/RUN/C.ZDB/x.TEXT", "x");
	refused("an entry that its reader does not take", "GAME/RUN/A.ZDB/new.MSNd", "x");
	refused("a whole ZDB that is none", "GAME/RUN/TWICE.ZDB", "x");
	std::string broken = zdbOf({{"new", "TEXT", "abc"}});
	broken[broken.rfind("abc") + 2] = 'X';
	refused("a whole ZDB with an entry that is not as its CRC says", "GAME/RUN/TWICE.ZDB", broken);
	refused("a whole ZDB with an entry that its reader does not take", "GAME/RUN/TWICE.ZDB", zdbOf({{"new", "MSNd", "x"}}));

	{
		Scratch odd;
		odd.write("s/GAME/RUN/D.ZDB/odd.MSNd", "nor this");
		odd.write("t/GAME/RUN/TWICE.ZDB", zdbOf({{"same", "TEXT", "z"}}));
		odd.write("t/GAME/RUN/C.ZDB", zdbOf({{"new", "TEXT", "z"}}));
		Overlay overlay = overArchive(odd);
		check(has(overlay, Row::What::Replaced, "s", "GAME/RUN/D.ZDB/odd.MSNd") && has(overlay, Row::What::Replaced, "t", "GAME/RUN/TWICE.ZDB"), "what its readers do not take is taken where what it replaces was not either");
	}
	Scratch scratch;
	scratch.write("s/GAME/RUN/A.ZDB/new.TEXT", "x");
	scratch.write("s/GAME/RUN/S.ZAR", "x");
	scratch.write("s/GAME/RUN/TWICE.ZDB", zdbOf({{"new", "TEXT", "abc"}}));
	const Overlay overlay = overArchive(scratch);
	const auto why = [&](const std::string &path) {
		const auto row = std::ranges::find(overlay.rows(), path, &Row::path);
		return row == overlay.rows().end() ? "none" : row->why;
	};
	check(why("GAME/RUN/A.ZDB/new.TEXT") == why("GAME/RUN/S.ZAR") && !why("GAME/RUN/S.ZAR").empty() && why("GAME/RUN/S.ZAR") != "none" && why("GAME/RUN/TWICE.ZDB").empty(),
		  "what nothing reads is told to be unchecked, and a whole ZDB is checked");
}

// A table of texts as LOCZ has it: a head of 90 bytes, the texts, at 16 the rows of key and place, by key.
std::string loczOf(const std::vector<std::pair<std::uint32_t, std::string>> &texts) {
	const auto word = [](std::string &out, std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			out[at + i] = static_cast<char>(value >> (8 * i));
		}
	};
	std::string out(0x90, '\0');
	out.replace(0x38, 10, "states.rdr");
	std::vector<std::pair<std::uint32_t, std::uint32_t>> rows;
	for (const auto &[key, text] : texts) {
		rows.emplace_back(key, static_cast<std::uint32_t>(out.size()));
		out += text + '\0';
	}
	const auto bytes = static_cast<std::uint32_t>(out.size() - 0x90);
	out.resize((out.size() + 15) / 16 * 16, '\0');
	const auto table = static_cast<std::uint32_t>(out.size());
	std::ranges::sort(rows);
	for (const auto &[key, at] : rows) {
		out += std::string(8, '\0');
		word(out, out.size() - 8, key);
		word(out, out.size() - 4, at);
	}
	word(out, 0x20, bytes);
	word(out, 0x28, table);
	word(out, 0x2C, static_cast<std::uint32_t>(out.size()));
	word(out, 0x30, static_cast<std::uint32_t>(out.size()));
	word(out, 0x34, static_cast<std::uint32_t>(out.size() - table));
	word(out, 0x7C, 0x90);
	word(out, 0x80, bytes);
	return out;
}

std::string valvOf(const std::vector<std::pair<std::uint32_t, std::uint32_t>> &records) {
	std::string out;
	for (const auto &[key, value] : records) {
		for (const std::uint32_t word : {key, value}) {
			for (int i = 0; i < 4; ++i) {
				out += static_cast<char>(word >> (8 * i));
			}
		}
	}
	return out;
}

std::unique_ptr<vfs::Tree> discWithTables() {
	auto out = std::make_unique<MemoryTree>();
	out->add("UMD_DATA.BIN", "TEST-00001|rest");
	out->add("GAME/STATES.ZDB", zdbOf({{"states.rdr", "LOCZ", loczOf({{0x30000000, "third"}, {0x10000000, "first"}, {0x20000000, "second"}})},
									  {"values", "VALV", valvOf({{0xAAAAAAAA, 0x09000001}, {0xBBBBBBBB, 0x0B000002}, {0xAAAAAAAA, 0x09000003}})}}));
	return out;
}

// The texts of the overlay's table, by key, and the values of its VALV.
std::map<std::uint32_t, std::string> textsOf(Overlay &overlay) {
	std::map<std::uint32_t, std::string> out;
	const vfs::Entry *file = overlay.find("GAME/STATES.ZDB");
	formats::FileSource source(overlay, *file);
	const auto zdb = formats::Zdb::open(source);
	for (const auto &entry : zdb ? zdb->entries() : std::vector<formats::ZdbEntry>{}) {
		const auto data = zdb->load(entry);
		if (entry.typeName() == "LOCZ" && data) {
			const auto texts = formats::Texts::parse(*data);
			for (const std::uint32_t key : {0x10000000u, 0x20000000u, 0x30000000u, 0x40000000u}) {
				if (const auto text = texts ? texts->find(key) : std::nullopt) {
					out.emplace(key, std::string(*text));
				}
			}
		}
		if (entry.typeName() == "VALV" && data) {
			for (std::size_t at = 0; at + 8 <= data->size(); at += 8) {
				std::uint32_t key = 0, value = 0;
				for (std::size_t i = 0; i < 4; ++i) {
					key |= static_cast<std::uint32_t>((*data)[at + i]) << (8 * i);
					value |= static_cast<std::uint32_t>((*data)[at + 4 + i]) << (8 * i);
				}
				out[key] += (out[key].empty() ? "" : ",") + std::to_string(value & 0xFFFFFF) + "/" + std::to_string(value >> 24);
			}
		}
	}
	return out;
}

void tables() {
	const auto over = [](const Scratch &scratch) {
		auto folder = overrides::readFolder(scratch.path());
		return Overlay::over(discWithTables(), folder ? std::move(*folder) : overrides::Folder{});
	};
	Scratch scratch;
	scratch.write("10-a/GAME/STATES.ZDB/states.rdr.LOCZ/20000000.txt", "SECOND");
	scratch.write("10-a/GAME/STATES.ZDB/states.rdr.LOCZ/40000000.txt", "fourth");
	scratch.write("10-a/GAME/STATES.ZDB/values.VALV/AAAAAAAA.txt", "7\n");
	scratch.write("10-a/GAME/STATES.ZDB/values.VALV/CCCCCCCC.txt", "5 tag 0x0B");
	Overlay one = over(scratch);
	const auto texts = textsOf(one);
	check(!has(one, Row::What::Refused, "10-a") && texts.at(0x10000000) == "first" && texts.at(0x20000000) == "SECOND" && texts.at(0x30000000) == "third" && texts.at(0x40000000) == "fourth",
		  "a text is replaced and one added, the others stay");
	check(texts.at(0xAAAAAAAA) == "7/9,7/9" && texts.at(0xBBBBBBBB) == "2/11" && texts.at(0xCCCCCCCC) == "5/11", "a value is set where it is, in every record of it, and one added");
	check(has(one, Row::What::Replaced, "10-a", "GAME/STATES.ZDB/states.rdr.LOCZ/20000000.txt"), "each key has its row");

	scratch.write("20-b/GAME/STATES.ZDB/states.rdr.LOCZ/20000000.txt", "later");
	scratch.write("20-b/GAME/STATES.ZDB/states.rdr.LOCZ/10000000.txt", "also");
	Overlay two = over(scratch);
	const auto later = textsOf(two);
	check(later.at(0x20000000) == "later" && later.at(0x10000000) == "also" && later.at(0x40000000) == "fourth", "two sets add to one table, the later wins key by key");
	check(has(two, Row::What::Shadowed, "10-a", "GAME/STATES.ZDB/states.rdr.LOCZ/20000000.txt"), "and shadows only that key");
	check(one.fingerprint() != two.fingerprint(), "keys count for the fingerprint");

	const auto refused = [&](const std::string &what, const std::string &path, const std::string &text) {
		Scratch bad;
		bad.write("x/" + path, text);
		check(has(over(bad), Row::What::Refused, "x"), what + " is refused");
	};
	refused("a key not named by its hash", "GAME/STATES.ZDB/states.rdr.LOCZ/title.txt", "x");
	refused("a key of a table that is not there", "GAME/STATES.ZDB/other.LOCZ/10000000.txt", "x");
	refused("a key of what is no table", "GAME/STATES.ZDB/states.rdr.ZANM/10000000.txt", "x");
	refused("a text with a zero byte", "GAME/STATES.ZDB/states.rdr.LOCZ/10000000.txt", std::string("a\0b", 3));
	refused("a value that is not one", "GAME/STATES.ZDB/values.VALV/AAAAAAAA.txt", "seven");
	refused("a value of more than 24 bits", "GAME/STATES.ZDB/values.VALV/AAAAAAAA.txt", "16777216");
	refused("a key one level deeper", "GAME/STATES.ZDB/values.VALV/x/AAAAAAAA.txt", "1");
}

// A mission whose card has its name at 4, as the engine wants it of the list's.
dsl::Msnd missionOf(std::uint32_t name, std::uint32_t other = 0) {
	dsl::Msnd out;
	dsl::MsndRecord card;
	card.words.assign(0x8C / 4, 0);
	card.words[1] = name;
	card.vectors[0x30] = {{other, other + 1, other + 2}, std::nullopt};
	out.sections[0].push_back(card);
	return out;
}

std::string bytesOf(const std::vector<std::byte> &bytes) {
	std::string out;
	std::ranges::transform(bytes, std::back_inserter(out), [](std::byte b) { return static_cast<char>(b); });
	return out;
}

void missionList() {
	dsl::Minl list;
	list.head.assign(8, 0);
	list.head[0] = 0x10;
	for (const std::uint32_t name : {0x11111111u, 0x22222222u, 0x33333333u}) {
		dsl::MinlRecord record;
		record.words.assign(0x38 / 4, 0);
		record.words[0] = name;
		if (name != 0x33333333u) {
			record.intel = {1, name, 0, 0, 2, name, 0, 0};  // by rising influence, as the engine reads them
			record.mission = missionOf(name);
		}
		list.records.push_back(record);
	}
	const auto disc = [&] {
		auto out = std::make_unique<MemoryTree>();
		out->add("UMD_DATA.BIN", "TEST-00001|rest");
		out->add("GAME/LIBMISSI.ZDB", zdbOf({{"missions", "MINl", bytesOf(dsl::writeMinl(list))}}));
		return out;
	};
	const auto over = [&](const Scratch &scratch) {
		auto folder = overrides::readFolder(scratch.path());
		return Overlay::over(disc(), folder ? std::move(*folder) : overrides::Folder{});
	};
	const auto listOf = [](Overlay &overlay) -> std::optional<dsl::Minl> {
		formats::FileSource source(overlay, *overlay.find("GAME/LIBMISSI.ZDB"));
		const auto zdb = formats::Zdb::open(source);
		const auto data = zdb ? zdb->load(zdb->entries().front()) : std::unexpected(vfs::Error{});
		auto read = data ? dsl::readMinl(*data) : std::unexpected(std::string());
		return read ? std::optional(*read) : std::nullopt;
	};
	Scratch scratch;
	scratch.write("a/GAME/LIBMISSI.ZDB/missions.MINl/22222222.MSNd", bytesOf(dsl::writeMsnd(missionOf(0x22222222, 0x99))));
	Overlay overlay = over(scratch);
	const auto changed = listOf(overlay);
	const auto same = [](const std::optional<dsl::Msnd> &a, const std::optional<dsl::Msnd> &b) { return a && b && dsl::writeMsnd(*a) == dsl::writeMsnd(*b); };
	check(!has(overlay, Row::What::Refused, "a") && changed && same(changed->records[1].mission, missionOf(0x22222222, 0x99)) && same(changed->records[0].mission, list.records[0].mission) &&
			  changed->records[1].intel == list.records[1].intel && changed->records[2].words == list.records[2].words,
		  "a mission of the list is replaced by its name, with its intel, and the others stay");
	const auto refused = [&](const std::string &what, const std::string &file, const std::string &text) {
		Scratch bad;
		bad.write("x/GAME/LIBMISSI.ZDB/missions.MINl/" + file, text);
		check(has(over(bad), Row::What::Refused, "x"), what + " is refused");
	};
	refused("a name the list does not have", "44444444.MSNd", bytesOf(dsl::writeMsnd(missionOf(1))));
	refused("a record without a mission", "33333333.MSNd", bytesOf(dsl::writeMsnd(missionOf(1))));
	refused("what is no mission", "22222222.MSNd", "no mission");
	refused("a mission whose card has another name", "22222222.MSNd", bytesOf(dsl::writeMsnd(missionOf(0x11111111))));
	refused("a key named as a text", "22222222.txt", "x");
}

// A ZAR as docs/re/zar.md has it: the header, the names, the root and an entry of 16 bytes for each, data from the next 800 on,
// each at a multiple of 128 (or of 2048 where wide says so) with AF between, the last padded to 128.
std::string zarOf(const std::vector<std::pair<std::string, std::string>> &entries, bool wide = false) {
	const auto word = [](std::string &out, std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			out[at + i] = static_cast<char>(value >> (8 * i));
		}
	};
	constexpr std::uint32_t kAddress = 0x1000;  // where the names were in the tool that wrote it
	std::string names;
	std::vector<std::uint32_t> at;
	for (const auto &[name, data] : entries) {
		at.push_back(static_cast<std::uint32_t>(names.size()));
		names += name + '\0';
	}
	std::string head(0x64, '\0');
	word(head, 0x04, static_cast<std::uint32_t>(entries.size() + 1));
	word(head, 0x08, static_cast<std::uint32_t>(names.size()));
	word(head, 0x0C, kAddress);
	word(head, 0x10, 0x800);
	word(head, 0x60, 0x20002);
	std::string table(16 * (entries.size() + 1), '\0');
	word(table, 12, static_cast<std::uint32_t>(entries.size()));
	std::string data;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		const std::size_t step = wide ? 2048 : 128;
		data.resize((data.size() + step - 1) / step * step, '\xAF');
		word(table, 16 * (i + 1), kAddress + at[i]);
		word(table, 16 * (i + 1) + 4, static_cast<std::uint32_t>(data.size()));
		word(table, 16 * (i + 1) + 8, static_cast<std::uint32_t>(entries[i].second.size()));
		data += entries[i].second;
	}
	data.resize((data.size() + 127) / 128 * 128, '\xAF');
	std::string out = head + names + table;
	out.resize((out.size() + 0x7FF) / 0x800 * 0x800, '\0');
	return out + data;
}

// The entries of a ZAR of the overlay, as name=data.
std::vector<std::string> zarEntriesOf(Overlay &overlay, const std::string &path) {
	const vfs::Entry *file = overlay.find(path);
	if (file == nullptr) {
		return {"none"};
	}
	formats::FileSource source(overlay, *file);
	const auto zar = formats::Zar::open(source);
	if (!zar) {
		return {"error: " + zar.error().message};
	}
	std::vector<std::string> out;
	for (const formats::ZarEntry &entry : zar->entries()) {
		std::string data(entry.size, '\0');
		if (!source.read(entry.offset, std::as_writable_bytes(std::span(data)))) {
			return {"error"};
		}
		out.push_back(entry.name + "=" + data);
	}
	return out;
}

void zarEntries() {
	const std::string big(300, 'B');
	const auto disc = [&] {
		auto out = std::make_unique<MemoryTree>();
		out->add("UMD_DATA.BIN", "TEST-00001|rest");
		out->add("GAME/SND/V.ZAR", zarOf({{"hello", "one"}, {"same", "first"}, {"Same", "second"}, {"last", "end"}}));
		out->add("GAME/SND/W.ZAR", zarOf({{"a", "one"}, {"b", "two"}}, true));
		return out;
	};
	const auto over = [&](const Scratch &scratch) {
		auto folder = overrides::readFolder(scratch.path());
		check(folder.has_value(), "the folder is read");
		return Overlay::over(disc(), folder ? std::move(*folder) : overrides::Folder{});
	};
	{
		Scratch scratch;
		scratch.write("s/GAME/SND/V.ZAR/hello", "HI");
		scratch.write("s/GAME/SND/V.ZAR/SAME#2", big);
		Overlay overlay = over(scratch);
		check(zarEntriesOf(overlay, "GAME/SND/V.ZAR") == std::vector<std::string>{"hello=HI", "same=first", "Same=" + big, "last=end"},
			  "entries of a ZAR are replaced by name, the second of a name by #2, whatever its case");
		check(has(overlay, Row::What::Replaced, "s", "GAME/SND/V.ZAR/SAME#2"), "and listed");
		const vfs::Entry *file = overlay.find("GAME/SND/V.ZAR");
		const std::string original = zarOf({{"hello", "one"}, {"same", "first"}, {"Same", "second"}, {"last", "end"}});
		check(file != nullptr && file->size == original.size() + 2048, "one that grows past its room moves those after it on by 2048");
		formats::FileSource source(overlay, *file);
		const auto zar = formats::Zar::open(source);
		check(zar && zar->entries()[3].offset == 0x800 + 3 * 128 + 2048 && zar->entries()[1].offset == 0x800 + 128, "and the others keep their places");
		std::string gap(2, '\0');
		check(source.read(0x800 + 2, std::as_writable_bytes(std::span(gap))) && gap == "\xAF\xAF", "room that data does not fill is AF");
	}
	{
		Scratch scratch;
		scratch.write("s/GAME/SND/W.ZAR/b", big);
		Overlay overlay = over(scratch);
		const vfs::Entry *file = overlay.find("GAME/SND/W.ZAR");
		formats::FileSource source(overlay, *file);
		const auto zar = formats::Zar::open(source);
		check(zar && zar->entries()[1].offset % 2048 == 0 && zarEntriesOf(overlay, "GAME/SND/W.ZAR")[1] == "b=" + big, "an entry at a multiple of 2048 stays at one");
	}
	{
		Scratch scratch;
		Overlay overlay = over(scratch);
		Scratch none;
		none.write("s/GAME/SND/V.ZAR/hello", "one");
		Overlay same = over(none);
		const auto bytes = [](Overlay &o) {
			const vfs::Entry *file = o.find("GAME/SND/V.ZAR");
			std::string out(file->size, '\0');
			check(o.read(*file, 0, std::as_writable_bytes(std::span(out))).has_value(), "a ZAR is read");
			return out;
		};
		check(bytes(same) == bytes(overlay), "an entry replaced by the same data gives the disc's bytes");
	}
	const auto refused = [&](const std::string &what, const std::string &path) {
		Scratch scratch;
		scratch.write("bad/" + path, "x");
		Overlay overlay = over(scratch);
		check(has(overlay, Row::What::Refused, "bad"), what + " is refused");
	};
	{
		Scratch scratch;
		scratch.write("s/GAME/SND/V.ZAR/new", "NEW");
		scratch.write("s/GAME/SND/V.ZAR/Another", big);
		Overlay overlay = over(scratch);
		check(zarEntriesOf(overlay, "GAME/SND/V.ZAR") == std::vector<std::string>{"hello=one", "same=first", "Same=second", "last=end", "Another=" + big, "new=NEW"},
			  "entries that the ZAR does not have are added after its own, by name");
		check(has(overlay, Row::What::Added, "s", "GAME/SND/V.ZAR/new") && has(overlay, Row::What::Added, "s", "GAME/SND/V.ZAR/Another"), "and listed as added");
		const vfs::Entry *file = overlay.find("GAME/SND/V.ZAR");
		formats::FileSource source(overlay, *file);
		const auto zar = formats::Zar::open(source);
		check(zar && (zar->entries()[4].offset - 0x800) % 2048 == 0 && (zar->entries()[5].offset - 0x800) % 2048 == 0 && file->size % 128 == 0, "each at a multiple of 2048, and the file ends at one of 128");
	}
	{
		Scratch scratch;
		for (int i = 0; i < 120; ++i) {
			scratch.write("s/GAME/SND/V.ZAR/n" + std::to_string(1000 + i), std::to_string(i));
		}
		Overlay overlay = over(scratch);
		const auto all = zarEntriesOf(overlay, "GAME/SND/V.ZAR");
		const vfs::Entry *file = overlay.find("GAME/SND/V.ZAR");
		formats::FileSource source(overlay, *file);
		const auto zar = formats::Zar::open(source);
		check(all.size() == 124 && all[0] == "hello=one" && all[3] == "last=end" && all[123] == "n1119=119" && zar && zar->entries()[0].offset == 0x1000,
			  "with more names than the room before the data, the data moves on by 800 and its entries with it");
	}
	refused("a third of a name that is there twice", "GAME/SND/V.ZAR/same#3");
	refused("#1", "GAME/SND/V.ZAR/same#1");
	refused("removing", "GAME/SND/V.ZAR/_archive.txt");
	refused("an entry inside an entry", "GAME/SND/V.ZAR/hello/x");
}

}  // namespace

int main() {
	missionList();
	tables();
	opening();
	options();
	replacing();
	refusing();
	limits();
	changing();
	id();
	names();
	entries();
	refusingEntries();
	zarEntries();
	return failures == 0 ? 0 : 1;
}
