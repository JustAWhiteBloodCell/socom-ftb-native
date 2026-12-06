// Fireteam Bravo 1's keyboards on the screen, read from a made-up UIParams.rdr tree.
#include <cstdio>
#include <string>
#include <vector>

#include "formats/soft_keyboard.h"

using namespace socom;
using formats::ZrdrNode;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

struct Tree {
	formats::Zrdr zrdr;
	ZrdrNode text(const std::string &value) {
		ZrdrNode out;
		out.type = static_cast<std::uint16_t>(ZrdrNode::Kind::String);
		out.string = static_cast<std::uint32_t>(zrdr.strings.size());
		zrdr.strings.push_back(value);
		return out;
	}
	static ZrdrNode number(std::uint32_t value) {
		ZrdrNode out;
		out.type = static_cast<std::uint16_t>(ZrdrNode::Kind::Integer);
		out.value = value;
		return out;
	}
	static ZrdrNode list(std::vector<ZrdrNode> children) {
		ZrdrNode out;
		out.children = std::move(children);
		return out;
	}
};

// Two keyboards: one of two rows, a key over two cells and the key of character 34, switching to the second, which has one cell and
// no SwitchTargets.
formats::Zrdr params(bool sameRows = true) {
	Tree t;
	ZrdrNode first = Tree::list({t.text("Name"), Tree::list({t.text("KEYBOARD")}), t.text("Grid"),
								 Tree::list({Tree::list({t.text("A"), t.text("Enter"), t.text("Enter")}),
											 Tree::list(sameRows ? std::vector{t.text("b"), Tree::number(34), t.text("Exit")} : std::vector{t.text("b")})}),
								 t.text("SwitchTargets"), Tree::list({t.text("KEYBOARD2")})});
	ZrdrNode second = Tree::list({t.text("Name"), Tree::list({t.text("KEYBOARD2")}), t.text("Grid"), Tree::list({Tree::list({t.text("null")})})});
	t.zrdr.top.children = {t.text("CommonSoftKeyboardProps"), Tree::list({}), t.text("SoftKeyboards"), Tree::list({first, second})};
	return t.zrdr;
}

}  // namespace

int main() {
	const auto read = formats::softKeyboards(params());
	check(read && read->size() == 2, "both keyboards: " + (read ? std::string() : read.error().message));
	if (read && read->size() == 2) {
		const formats::SoftKeyboard &first = read->front();
		check(first.name == "KEYBOARD" && first.switchTo == "KEYBOARD2", "a keyboard's name and the one it switches to");
		check(first.grid == std::vector<std::vector<std::string>>{{"A", "Enter", "Enter"}, {"b", "34", "Exit"}}, "its grid, a number as its digits");
		check(read->back().switchTo.empty() && read->back().grid.size() == 1, "one that switches to none");
	}
	formats::Zrdr wrapped = params();
	wrapped.top.children = {Tree::list(wrapped.top.children)};
	check(formats::softKeyboards(wrapped) && formats::softKeyboards(wrapped)->size() == 2, "the keys in the top's one list");
	check(!formats::softKeyboards(params(false)), "rows that are not as long");
	formats::Zrdr none = params();
	none.top.children[2] = none.top.children[0];
	check(!formats::softKeyboards(none), "no SoftKeyboards");
	formats::Zrdr unnamed = params();
	unnamed.top.children[3].children[0].children[1].children.clear();
	check(!formats::softKeyboards(unnamed), "a keyboard without a name");
	formats::Zrdr gridless = params();
	gridless.top.children[3].children[1].children[2] = gridless.top.children[3].children[1].children[0];
	check(!formats::softKeyboards(gridless), "a keyboard without a grid");
	formats::Zrdr badCell = params();
	badCell.top.children[3].children[0].children[3].children[0].children[0] = Tree::list({});
	check(!formats::softKeyboards(badCell), "a cell that is a list");
	formats::Zrdr badString = params();
	badString.top.children[3].children[0].children[3].children[0].children[0].string = 999;
	check(!formats::softKeyboards(badString), "a cell whose text is past the strings");
	if (failures == 0) {
		std::printf("soft_keyboard: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
