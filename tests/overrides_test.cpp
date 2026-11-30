#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>

#include "overrides/overlay.h"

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
		std::string name = (fs::temp_directory_path() / "socom-overrides-XXXXXX").string();
		path_ = ::mkdtemp(name.data()) == nullptr ? fs::path() : fs::path(name);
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

std::unique_ptr<vfs::Tree> disc() {
	auto out = std::make_unique<MemoryTree>();
	out->add("UMD_DATA.BIN", "TEST-00001|rest");
	out->add("GAME/RUN/A.ZDB", "disc a");
	out->add("GAME/RUN/B.ZDB", "disc b");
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
		check(textOf(none, "game/run/a.zdb") == "disc a" && none.rows().empty() && none.fingerprint() == cache::Digest{}, "nothing without sets");
	}
	scratch.write("10-first/game/Run/a.zdb", "mine");
	scratch.write("10-first/game/Run/New/C.ZDB", "added");
	scratch.write("10-first/_notes.txt", "not an override");
	scratch.write("10-first/UMD_DATA.BIN", "TEST-99999|");
	scratch.write("_off/GAME/RUN/B.ZDB", "off");
	Overlay one = over(scratch);
	check(textOf(one, "GAME/RUN/A.ZDB") == "mine" && textOf(one, "GAME/RUN/B.ZDB") == "disc b", "a file is replaced, whatever its case, and no other");
	check(one.find("GAME/RUN/A.ZDB")->path == "GAME/RUN/A.ZDB", "it is spelled as the disc does");
	check(textOf(one, "GAME/RUN/NEW/C.ZDB") == "added" && one.find("game/run/new/c.zdb")->path == "GAME/RUN/New/C.ZDB", "a file is added, in a new directory");
	check(one.find("game/run/new") != nullptr && one.find("game/run/new")->directory, "which is in the tree");
	check(textOf(one, "UMD_DATA.BIN") == "TEST-00001|rest" && has(one, Row::What::Unused, "10-first", "UMD_DATA.BIN"), "the disc's ID is the disc's");
	check(one.find("_notes.txt") == nullptr && one.rows().size() == 4, "names with _ are no overrides");
	check(has(one, Row::What::Replaced, "10-first", "GAME/RUN/A.ZDB") && has(one, Row::What::Added, "10-first", "GAME/RUN/New/C.ZDB") && has(one, Row::What::Off, "_off"), "rows");

	scratch.write("20-second/GAME/RUN/A.ZDB", "later");
	Overlay two = over(scratch);
	check(textOf(two, "GAME/RUN/A.ZDB") == "later" && has(two, Row::What::Shadowed, "10-first", "GAME/RUN/A.ZDB") && has(two, Row::What::Replaced, "20-second", "GAME/RUN/A.ZDB"), "the later set wins");
	check(one.fingerprint() != two.fingerprint(), "other content, another fingerprint");
	fs::rename(scratch.path() / "20-second", scratch.path() / "30-renamed");
	check(over(scratch).fingerprint() == two.fingerprint(), "the name of a set does not count");
}

void refusing() {
	const auto refused = [](const std::string &what, const std::function<void(const Scratch &)> &make) {
		Scratch scratch;
		scratch.write("bad/GAME/RUN/A.ZDB", "bad");
		scratch.write("good/GAME/RUN/B.ZDB", "good");
		make(scratch);
		Overlay overlay = over(scratch);
		check(has(overlay, Row::What::Refused, "bad") && textOf(overlay, "GAME/RUN/A.ZDB") == "disc a", what + " refuses the whole set");
		check(textOf(overlay, "GAME/RUN/B.ZDB") == "good", what + " leaves the others");
	};
	refused("a link to a file", [](const Scratch &s) { fs::create_symlink("/etc/hostname", s.path() / "bad/GAME/LINK"); });
	refused("a link to a directory", [](const Scratch &s) { fs::create_directory_symlink("/etc", s.path() / "bad/GAME/LINK"); });
	refused("a pipe", [](const Scratch &s) { check(::mkfifo((s.path() / "bad/GAME/PIPE").c_str(), 0600) == 0, "pipe made"); });
	refused("a name twice", [](const Scratch &s) { s.write("bad/GAME/RUN/a.zdb", "again"); });
	refused("a directory twice", [](const Scratch &s) { s.write("bad/game/OTHER.ZDB", "again"); });
	refused("a name no disc has", [](const Scratch &s) { s.write("bad/GAME/RUN/\xC3\xA4.ZDB", "x"); });
	refused("a backslash", [](const Scratch &s) { s.write("bad/GAME/RUN/x\\y", "x"); });
	refused("a file over a directory", [](const Scratch &s) {
		fs::remove_all(s.path() / "bad/GAME/RUN");
		s.write("bad/GAME/RUN", "x");
	});
	refused("an entry of an archive", [](const Scratch &s) { s.write("bad/GAME/RUN/B.ZDB/ONE.AAAA", "x"); });

	Scratch scratch;
	fs::create_directory_symlink("/etc", scratch.path() / "link");
	scratch.write("file", "x");
	const Overlay overlay = over(scratch);
	check(has(overlay, Row::What::Refused, "link") && has(overlay, Row::What::Refused, "file"), "a set is a directory");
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
	scratch.write("set/GAME/RUN/A.ZDB", "before");
	Overlay overlay = over(scratch);
	const vfs::Entry file = *overlay.find("GAME/RUN/A.ZDB");
	std::vector<std::byte> bytes(3);
	check(overlay.read(file, 3, bytes) && bytes[0] == std::byte{'o'}, "a part is read");
	check(!overlay.read(file, 4, bytes) && !overlay.read(file, ~std::uint64_t{0}, bytes), "not beyond the end");
	fs::remove(scratch.path() / "set/GAME/RUN/A.ZDB");
	check(!overlay.read(file, 0, bytes), "a file that is gone");
	fs::create_symlink("/etc/hostname", scratch.path() / "set/GAME/RUN/A.ZDB");
	check(!overlay.read(file, 0, bytes), "a link in its place");
	fs::remove(scratch.path() / "set/GAME/RUN/A.ZDB");
	scratch.write("set/GAME/RUN/A.ZDB", "after it all");
	check(!overlay.read(file, 0, bytes), "another file in its place");
}

void id() {
	auto tree = disc();
	check(vfs::discId(*tree) == "TEST-00001", "the disc's ID");
	MemoryTree without, broken;
	broken.add("UMD_DATA.BIN", "no end");
	check(!vfs::discId(without) && !vfs::discId(broken), "no ID");
}

}  // namespace

int main() {
	replacing();
	refusing();
	limits();
	changing();
	id();
	return failures == 0 ? 0 : 1;
}
