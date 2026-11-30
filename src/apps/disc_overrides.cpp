// Lists the overrides of a disc and what became of them.
#include <algorithm>
#include <cstdio>

#include "overrides/open.h"

using namespace socom;

int main(int argc, char **argv) {
	overrides::Choice choice;
	bool good = argc >= 2;
	for (int i = 2; good && i < argc; ++i) {
		good = overrides::take(choice, argc, argv, i);
	}
	if (!good) {
		std::fprintf(stderr, "usage: disc_overrides IMAGE %s\n", overrides::kOptions);
		return 2;
	}
	const auto opened = overrides::open(argv[1], choice);
	if (!opened) {
		std::fprintf(stderr, "%s\n", opened.error().message.c_str());
		return 1;
	}
	const auto lines = overrides::describe(*opened);
	for (const std::string &line : lines) {
		std::printf("%s\n", line.c_str());
	}
	if (lines.empty()) {
		std::printf("no overrides for %s%s\n", opened->disc.c_str(), opened->folder.empty() ? "" : (" in " + opened->folder.string()).c_str());
	}
	return std::ranges::any_of(opened->rows, [](const overrides::Row &row) { return row.what == overrides::Row::What::Refused; }) ? 1 : 0;
}
