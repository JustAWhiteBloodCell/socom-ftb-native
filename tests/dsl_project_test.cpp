#include <cstdio>
#include <fstream>
#include <random>

#include "dsl/known.h"
#include "dsl/project.h"
#include "formats/names.h"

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

void known() {
	const std::uint32_t gate = formats::nameHash("gate_open"), spaced = formats::nameHash("two words"), keyword = formats::nameHash("wait");
	dsl::NameFinder finder({gate, spaced, keyword, 0x12345678});
	using namespace std::string_literals;
	const std::string text = "\x01\x02gate_open\x00path/to/gate_open.x\x00two words\x00wait\x00"s;
	const auto all = bytes(text);
	finder.feed(std::span(all).first(5));
	finder.feed(std::span(all).subspan(5));
	finder.end();
	const auto &found = finder.found();
	check(found.size() == 3 && found.at(gate).size() == 1 && found.contains(spaced) && found.contains(keyword), "strings, also cut between pieces and inside paths");
	const auto words = dsl::usable(found);
	check(words.size() == 1 && words.at(gate) == "gate_open", "what a source can write: no spaces, no keyword");

	Scratch scratch;
	const std::string written = dsl::writeNames("TEST-00001", found);
	std::ofstream(scratch.path() / "disc.names", std::ios::binary) << written;
	const auto read = dsl::readNames(scratch.path() / "disc.names", "TEST-00001");
	check(read && *read == words && !written.contains("two words"), "written and read again");
	check(!dsl::readNames(scratch.path() / "disc.names", "TEST-00002"), "of another disc it is refused");
	std::ofstream(scratch.path() / "bad.names", std::ios::binary) << "socom-names 1 TEST-00001\nsymbol #12345678 gate_open true\n";
	check(!dsl::readNames(scratch.path() / "bad.names", "TEST-00001"), "a name that is not of its hash is refused");

	// mine.names: labels for any hash, but only where labels are allowed; a guess must still be of its hash.
	std::ofstream(scratch.path() / "mine.names", std::ios::binary) << "socom-names 1 TEST-00001\nsymbol #12345678 crane label\n\nsymbol #00000009 wait label\n";
	const auto mine = dsl::readNames(scratch.path() / "mine.names", "TEST-00001", true);
	check(mine && mine->size() == 1 && mine->at(0x12345678) == "crane", "a label is read from mine.names; a word of the language is no label");
	check(!dsl::readNames(scratch.path() / "mine.names", "TEST-00001"), "a label where only names of their hash may be is refused");
	const std::string guessedText = dsl::writeGuesses("TEST-00001", {{gate, {"gate_open"}}});
	std::ofstream(scratch.path() / "guessed.names", std::ios::binary) << guessedText;
	const auto guessed = dsl::readNames(scratch.path() / "guessed.names", "TEST-00001");
	check(guessedText.contains(" gate_open guess\n") && guessed && guessed->at(gate) == "gate_open", "guesses written and read again");
	std::ofstream(scratch.path() / "bad.names", std::ios::binary) << "socom-names 1 TEST-00001\nsymbol #12345678 gate_open guess\n";
	check(!dsl::readNames(scratch.path() / "bad.names", "TEST-00001"), "a guess that is not of its hash is refused");

	// Yours first, then the disc's, then guessed; a name an earlier hash has is not given to another.
	const std::map<std::uint32_t, std::string> labels{{gate, "my_gate"}}, disc{{gate, "gate_open"}, {7, "crane"}}, guesses{{7, "other"}, {8, "my_gate"}, {9, "spare"}};
	const auto merged = dsl::merged({&labels, &disc, &guesses});
	check(merged == std::map<std::uint32_t, std::string>{{gate, "my_gate"}, {7, "crane"}, {9, "spare"}}, "names merged in their order");
}

}  // namespace

int main() {
	known();
	names();
	workTrees();
	sets();
	return failures == 0 ? 0 : 1;
}
