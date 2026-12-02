#include <cstdio>
#include <fstream>
#include <random>

#include "dsl/project.h"

using namespace socom;
namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

class Scratch {
public:
	Scratch() {
		std::random_device chance;
		do {
			path_ = fs::temp_directory_path() / ("socom-project-" + std::to_string(chance()));
		} while (!fs::create_directory(path_));
	}
	Scratch(const Scratch &) = delete;
	Scratch &operator=(const Scratch &) = delete;
	~Scratch() {
		std::error_code ignored;
		fs::remove_all(path_, ignored);
	}
	const fs::path &path() const { return path_; }

private:
	fs::path path_;
};

std::string text(const fs::path &file) {
	std::ifstream in(file, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}

std::vector<std::byte> bytes(std::string_view value) {
	std::vector<std::byte> out;
	for (const char c : value) {
		out.push_back(static_cast<std::byte>(c));
	}
	return out;
}

void names() {
	check(dsl::entryFile("mission.rdr", "ZANM") == "mission.rdr.ZANM", "a plain name");
	check(dsl::entryFile("a/b\\c", "DEP_") == "a%2Fb%5Cc.DEP_" && dsl::entryFile("_x", ".SIZ") == "%5Fx..SIZ" && dsl::entryFile(".x", "TEXT") == "%2Ex.TEXT",
		  "odd bytes and a first _ or dot by their numbers, as overrides read them");
}

void workTrees() {
	Scratch scratch;
	fs::create_directories(scratch.path() / "repo/.git");
	fs::create_directories(scratch.path() / "repo/src/deep");
	fs::create_directories(scratch.path() / "repo/.harness/sets");
	fs::create_directories(scratch.path() / "elsewhere");
	check(dsl::inWorkTree(scratch.path() / "repo/src/deep") && dsl::inWorkTree(scratch.path() / "repo/not/yet/made"), "inside a work tree, made or not");
	check(!dsl::inWorkTree(scratch.path() / "repo/.harness/sets") && !dsl::inWorkTree(scratch.path() / "elsewhere"), "but below .harness, and outside");
	fs::create_directories(scratch.path() / "worktree");
	std::ofstream(scratch.path() / "worktree/.git") << "gitdir: elsewhere\n";
	check(dsl::inWorkTree(scratch.path() / "worktree/x"), "a work tree whose .git is a file");
}

void sets() {
	Scratch scratch;
	const fs::path folder = scratch.path() / "overrides/TEST-00001";
	const dsl::Set first{{{"GAME/RUN/A.ZDB/one.ZANM", bytes("first")}, {"GAME/RUN/B.ZDB/two.ZANM", bytes("two")}}, "made from x\n"};
	check(dsl::writeSet(folder, "mission-x", first).has_value(), "a set is written");
	check(text(folder / "mission-x/GAME/RUN/A.ZDB/one.ZANM") == "first" && text(folder / "mission-x" / dsl::kCompiled) == "made from x\n", "with its files and what it was made from");
	const dsl::Set second{{{"GAME/RUN/A.ZDB/one.ZANM", bytes("second")}}, "made again\n"};
	check(dsl::writeSet(folder, "mission-x", second).has_value(), "and again");
	check(text(folder / "mission-x/GAME/RUN/A.ZDB/one.ZANM") == "second" && !fs::exists(folder / "mission-x/GAME/RUN/B.ZDB"), "replaced whole: what is no more is gone");
	check(!fs::exists(folder / "_mission-x.new") && !fs::exists(folder / "_mission-x.old"), "nothing is left beside it");

	fs::create_directories(folder / "mine/GAME");
	std::ofstream(folder / "mine/GAME/x") << "your own";
	const auto foreign = dsl::writeSet(folder, "mine", second);
	check(!foreign && text(folder / "mine/GAME/x") == "your own", "a set that the tool did not make is left as it is");
	for (const std::string name : {"", "_off", ".x", "a/b"}) {
		check(!dsl::writeSet(folder, name, second), "no set called '" + name + "'");
	}
	check(!dsl::writeSet(folder, "mission-y", dsl::Set{{{"../out", bytes("x")}}, ""}) && !fs::exists(folder / "out"), "nothing outside the set");
	fs::create_directories(scratch.path() / "repo/.git");
	check(!dsl::writeSet(scratch.path() / "repo/overrides", "mission-x", first) && !fs::exists(scratch.path() / "repo/overrides"), "nothing into a work tree");
}

}  // namespace

int main() {
	names();
	workTrees();
	sets();
	return failures == 0 ? 0 : 1;
}
