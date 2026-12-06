// The dialogs of Fireteam Bravo 1's UI__ entries: which scripts opening one runs.
#include <cstdio>
#include <string>

#include "formats/ui_scene.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Bytes = std::vector<std::byte>;

void put(Bytes &out, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		out[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// Two dialogs: the first's name at 40 with three slots at 100, a script, an empty one and another script; the second's name at 80 with none.
Bytes entry() {
	Bytes out(0x100 + 3 * 0x50);
	const auto name = [&](std::size_t at, const std::string &text) {
		for (std::size_t i = 0; i < text.size(); ++i) {
			out[at + i] = static_cast<std::byte>(text[i]);
		}
	};
	put(out, 0x30, 0x100);
	put(out, 0x34, 0x100 + 3 * 0x50);
	name(0x40, "dlgMenu.rdr");
	put(out, 0x70, 0x100);
	put(out, 0x74, 0x100);
	name(0x80, "dlgOther.rdr");
	put(out, 0x100, 1);
	put(out, 0x104, 0xAAAA);
	put(out, 0x150, 0);
	put(out, 0x154, 0xBBBB);
	put(out, 0x1A0, 1);
	put(out, 0x1A4, 0xCCCC);
	return out;
}

}  // namespace

int main() {
	const Bytes bytes = entry();
	const auto menu = formats::dialogScripts(bytes, "dlgMenu.rdr");
	check(menu && *menu == std::vector<std::uint32_t>{0xAAAA, 0xCCCC}, "the scripts of a dialog, in order, without slots of another kind");
	const auto other = formats::dialogScripts(bytes, "dlgOther.rdr");
	check(other && other->empty(), "a dialog that runs nothing");
	check(!formats::dialogScripts(bytes, "dlgNone.rdr"), "a dialog that is not there");
	check(!formats::dialogScripts(bytes, "dlgMenu"), "only a whole name");
	check(!formats::dialogScripts(bytes, ""), "no name");

	Bytes bad = bytes;
	put(bad, 0x34, 0x100 + 0x40);
	check(!formats::dialogScripts(bad, "dlgMenu.rdr"), "slots that are not whole");
	put(bad, 0x34, 0x10000);
	check(!formats::dialogScripts(bad, "dlgMenu.rdr"), "a list past the end");
	put(bad, 0x30, 0x200);
	put(bad, 0x34, 0x100);
	check(!formats::dialogScripts(bad, "dlgMenu.rdr"), "a list that ends before it begins");
	for (std::size_t n = 0; n <= bytes.size(); n += 5) {
		(void)formats::dialogScripts(std::span(bytes).first(n), "dlgMenu.rdr");
	}

	if (failures == 0) {
		std::printf("ui_scene: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
