#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>
#include <random>

#include "dsl/source.h"
#include "dsl/texts.h"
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

// The example of docs/design/mission-dsl.md, which is made up: no such level, people or texts are on any disc.
const std::string kExample =
	"socom-mission 1\n"
	"game UCUS-98645\n"
	"base \"PSP_GAME/USRDIR/RUN/QUARRY_SP\"\n"
	"pin  SP.ZDB MSNd 5b1e09c4d2a7f0e3b6a1c8d9e2f3a4b5c6d7e8f9a0b1c2d3e4f5a6b7c8d9e0f1            # written by the tool: SHA-256 of what it was made from\n"
	"\n"
	"names {\n"
	"\tgate_open, siren, alarm_level       # true names: the hash is their CRC-32\n"
	"\tcrane     = #7A3F1C22               # a label for a hash whose true name nobody knows\n"
	"\traider_a  = #11D0E6B4\n"
	"\traider_b  = #C2094AF7\n"
	"\trifle     = #5E33A901\n"
	"}\n"
	"\n"
	"text QUARRY_TITLE  \"Quiet Quarry\"\n"
	"text QUARRY_CLEAR  \"Clear the yard\"\n"
	"text QUARRY_OUT    \"Leave by the gate\"\n"
	"card { title QUARRY_TITLE }\n"
	"\n"
	"hide crane\n"
	"start player   at (120, 4.5, -310) facing 90\n"
	"start teammate at (110, 4.5, -318) facing 90\n"
	"player carries [rifle]\n"
	"\n"
	"region yard on ground cells (12, 40) size (30, 22)\n"
	"region gate on ground cells (44, 47) size (4, 6)\n"
	"\n"
	"kind   raider = [raider_a, raider_b]\n"
	"lineup pair   = [raider 1..2]\n"
	"group  yard_men like @3 in yard { cells [(2, 3), (9, 14)]  height 4.5  first lineup pair x 1 }\n"
	"group  shed_men like @3 in yard { cells [(20, 5), (21, 8)] height 4.5  first raider 1 }\n"
	"area   yard_area { 1 of [yard_men, shed_men] }      # one of the two, at random\n"
	"\n"
	"variable gate_open   = 0\n"
	"variable alarm_level = 0\n"
	"\n"
	"task clear  = eliminate [yard_area]\n"
	"task leave  = reach [gate]\n"
	"\n"
	"objective o_clear primary from start {\n"
	"\ttitle QUARRY_CLEAR   needs [[clear]]   then open_gate\n"
	"}\n"
	"objective o_out primary way out {\n"
	"\ttitle QUARRY_OUT     active gate_open  needs [[leave]]\n"
	"}\n"
	"\n"
	"script open_gate called {\n"
	"\tobject arm = crane\n"
	"\tmain {\n"
	"\t\twait 1.5s\n"
	"\t\tshow arm\n"
	"\t\tset gate_open = 1\n"
	"\t}\n"
	"}\n"
	"\n"
	"script watch_gate starts {\n"
	"\tmain {\n"
	"\t\twait until every 10f: in_region(player, gate) and alarm_level < 2\n"
	"\t\tif chance 0.5 {\n"
	"\t\t\tset alarm_level += 1\n"
	"\t\t\tcall siren and wait\n"
	"\t\t} elseif gate_open == 0, alarm_level == 1 {\n"
	"\t\t\tcall sequence late\n"
	"\t\t}\n"
	"\t}\n"
	"\tlate on call {\n"
	"\t\top 0x1E flags 0 [00010002 3F800000]     # a command without a spec, kept as it is\n"
	"\t}\n"
	"}\n"
	"\n"
	"script siren called like @12 { main { wait 2s..5s } }\n";

struct Read {
	dsl::Messages messages;
	dsl::Mission mission;
};

Read readText(const std::string &text) {
	Read out;
	out.mission = dsl::read("quarry.mission", text, out.messages);
	return out;
}

// Whether a message of this kind says this, at this line and column.
bool says(const Read &read, const std::string &part, std::uint32_t line = 0, std::uint32_t column = 0, dsl::Message::Kind kind = dsl::Message::Kind::Error) {
	return std::ranges::any_of(read.messages.all(), [&](const dsl::Message &m) {
		return m.kind == kind && m.text.contains(part) && (line == 0 || m.place.line == line) && (column == 0 || m.place.column == column);
	});
}

std::string all(const Read &read) {
	std::string out;
	for (const auto &m : read.messages.all()) {
		out += dsl::describe(m, read.mission);
	}
	return out;
}

void example() {
	const Read read = readText(kExample);
	check(!read.messages.failed(), "the example has no errors:\n" + all(read));
	const auto &names = read.mission.names.byText;
	check(names.contains("gate_open") && !names.at("gate_open").label && names.at("gate_open").hash == 0xBD233695u, "a true name's hash is its CRC-32");
	check(names.contains("crane") && names.at("crane").label && names.at("crane").hash == 0x7A3F1C22u, "a label has its hash");
	for (const char *declared : {"QUARRY_TITLE", "yard", "raider", "pair", "yard_men", "yard_area", "clear", "o_out", "open_gate", "arm", "late", "siren"}) {
		check(names.contains(declared), std::string("declared: ") + declared);
	}
	check(names.at("late").declared == "sequence" && names.at("yard_men").declared == "group", "what declared them");
	// if ... { } elseif ... { } is one form.
	const auto &script = read.mission.forms;
	const auto watch = std::ranges::find_if(script, [](const dsl::Form &f) { return f.items.size() > 1 && f.items[1].is("watch_gate"); });
	check(watch != script.end() && watch->items.back().kind == dsl::Item::Kind::Block, "a script has its block");
	if (watch != script.end()) {
		const auto &main = watch->items.back().forms.at(0).items.back().forms;
		check(main.size() == 2 && main[1].items[0].is("if") && std::ranges::count_if(main[1].items, [](const dsl::Item &i) { return i.kind == dsl::Item::Kind::Block; }) == 2,
			  "if, elseif and their blocks are one form");
	}
}

void slips() {
	std::string text = kExample;
	text.replace(text.find("active gate_open"), 16, "active gate_opn");
	const Read read = readText(text);
	const std::string told = all(read);
	check(read.messages.errors() == 1 && says(read, "unknown name 'gate_opn': did you mean 'gate_open' (line 7)?", 0, 30), "a slip, and what was meant:\n" + told);
	check(told.contains("quarry.mission:") && told.contains("\n    \ttitle QUARRY_OUT     active gate_opn  needs [[leave]]\n    \t                            ^\n"), "with the line and a mark under it:\n" + told);
}

void words() {
	check(says(readText("x #7A3F1C2\n"), "eight hexadecimal digits"), "a hash of seven digits");
	check(says(readText("x #7A3F1C2G\n"), "eight hexadecimal digits"), "a hash that is not hexadecimal");
	check(says(readText("text A \"open\nB\n"), "does not end on its line"), "a text that does not end");
	check(says(readText("text A \"a\\qb\"\n"), "\\ is followed by"), "an escape that is none");
	check(says(readText("set a = 3 ; b\n"), "a character that the language does not have"), "a character that is not one");
	const Read ranges = readText("variable a = 0\nscript s called { main { wait 2s..5s\n set a -= -3\n wait 1.5s form 0A } }\n");
	check(!ranges.messages.failed(), "ranges, signs and forms:\n" + all(ranges));
	const auto &waits = ranges.mission.forms.at(1).items.back().forms.at(0).items.back().forms.at(0).items;
	check(waits.size() == 4 && waits[1].text == "2s" && waits[2].is("..") && waits[3].text == "5s", "2s..5s is two numbers and ..");
	check(!readText("#  a comment\n# another\nvariable a = 1 #\n").messages.failed(), "comments");
}

void shapes() {
	check(says(readText("script s called {\n main {\n"), "a { that is not closed"), "a block that is not closed");
	check(says(readText("kind k = [a, b\n"), "a [ that is not closed"), "a list that is not closed");
	check(says(readText("variable a = 1 }\n"), "a } that closes nothing"), "a } too many");
	check(says(readText("kind k = [a, , b]\n"), "nothing between commas"), "an empty element");
	std::string deep = "variable a = ";
	for (int i = 0; i < 70; ++i) {
		deep += "[";
	}
	check(says(readText(deep + "\n"), "nested more than 64 deep"), "nesting has a limit");
	const Read lists = readText("names { a, b }\nkind k = [\n a,\n b\n]\n");
	check(!lists.messages.failed() && lists.mission.forms.at(1).items.back().elements.size() == 2, "inside brackets lines end nothing");
}

void names() {
	check(says(readText("variable wait = 1\n"), "a word of the language"), "a keyword is no name");
	check(says(readText("variable a = 1\nvariable a = 2\n"), "named twice; first at line 1"), "a name twice");
	check(says(readText("names { plumless, buckeroo }\n"), "the same hash as 'plumless'"), "two true names of one hash");
	check(says(readText("names { test }\n"), "stands for nothing"), "test is no name");
	check(says(readText("names { a, b = #E8B7BE43 }\n"), "a label for the hash of the true name 'a'"), "a label of a true name's hash");
	check(says(readText("names { b = #12345678, c = #12345678 }\n"), "two labels for one hash"), "two labels of one hash");
	check(says(readText("names { a = 5 }\n"), "a label has its hash"), "a label without a hash");
	check(says(readText("names { a b }\n"), "separated by commas"), "names without commas");
	const Read many = readText(std::string(150, '\n') + [] {
		std::string out;
		for (int i = 0; i < 150; ++i) {
			out += "set n" + std::to_string(i) + " = 1\n";
		}
		return out;
	}());
	check(many.messages.errors() == 150 && many.messages.all().size() == dsl::Messages::kMostErrors, "at most 100 errors are kept, all are counted");
}

class Scratch {
public:
	Scratch() {
		std::random_device chance;
		do {
			path_ = fs::temp_directory_path() / ("socom-dsl-" + std::to_string(chance()));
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

void includes() {
	Scratch scratch;
	scratch.write("m/quarry.mission", "include \"parts/vars.mission\"\nset a = 2\n");
	scratch.write("m/parts/vars.mission", "variable a = 1\n");
	scratch.write("outside.mission", "variable b = 1\n");
	dsl::Messages messages;
	const auto mission = dsl::read(scratch.path() / "m/quarry.mission", messages);
	check(!messages.failed() && mission.files.size() == 2 && mission.forms.size() == 2 && mission.names.byText.contains("a"), "what is included is in its place");
	check(mission.forms.at(0).place.file == 1 && mission.files.at(1) == "parts/vars.mission", "and says where it is from");

	const auto refused = [&](const std::string &include, const std::string &said) {
		scratch.write("m/bad.mission", "include \"" + include + "\"\n");
		dsl::Messages told;
		(void)dsl::read(scratch.path() / "m/bad.mission", told);
		check(std::ranges::any_of(told.all(), [&](const dsl::Message &m) { return m.text.contains(said); }), "include " + include + ": " + said);
	};
	refused("../outside.mission", ". and .. are not followed");
	refused((scratch.path() / "outside.mission").generic_string(), "below the source's directory");
	refused("parts\\\\vars.mission", "below the source's directory");
	refused("none.mission", "no such file");
	refused("parts", "not a file");
	refused("bad.mission", "included twice");
	std::error_code error;
	fs::create_symlink(scratch.path() / "outside.mission", scratch.path() / "m/link.mission", error);
	if (!error) {
		refused("link.mission", "a link");
	}
	check(says(readText("include \"x\"\n"), "includes nothing"), "a text on its own includes nothing");

	scratch.write("m/big.mission", std::string(100, 'a'));
	dsl::Messages big;
	(void)dsl::read(scratch.path() / "m/big.mission", big, dsl::Limits{.fileBytes = 99});
	check(big.failed(), "a file has a size limit");
	scratch.write("m/loop.mission", "include \"loop2.mission\"\n");
	scratch.write("m/loop2.mission", "include \"loop.mission\"\n");
	dsl::Messages loop;
	(void)dsl::read(scratch.path() / "m/loop.mission", loop);
	check(loop.failed(), "a file that includes itself");
}

void texts() {
	const Read read = readText(kExample);
	dsl::Messages messages;
	const auto texts = dsl::textsOf(read.mission, messages);
	check(!messages.failed() && texts.size() == 3 && texts.at(formats::nameHash("QUARRY_TITLE")) == "Quiet Quarry" && dsl::ofAnEntry(read.mission), "the example's texts, by the CRC-32 of their keys");
	const Read alone = readText("socom-mission 1\ngame TEST-00001\ntext #12345678 \"by hash\"\ntext KEY \"by name\"\n");
	dsl::Messages told;
	const auto only = dsl::textsOf(alone.mission, told);
	check(!alone.messages.failed() && !told.failed() && only.size() == 2 && only.at(0x12345678) == "by hash" && only.at(formats::nameHash("KEY")) == "by name" && !dsl::ofAnEntry(alone.mission),
		  "a source of texts alone needs no entry");
	const Read twice = readText("text #12345678 \"a\"\ntext #12345678 \"b\"\n");
	dsl::Messages again;
	(void)dsl::textsOf(twice.mission, again);
	check(again.failed(), "a key's text twice is an error");
	dsl::Messages bad;
	(void)dsl::textsOf(readText("text KEY 12\n").mission, bad);
	check(bad.failed(), "a text in quotes");
}

}  // namespace

int main() {
	texts();
	example();
	slips();
	words();
	shapes();
	names();
	includes();
	return failures == 0 ? 0 : 1;
}
