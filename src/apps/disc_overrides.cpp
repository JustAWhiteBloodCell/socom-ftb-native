// Lists the overrides of a disc and what became of them.
#include <algorithm>
#include <cstdio>

#include <map>

#include "formats/zdb.h"
#include "overrides/open.h"
#include "overrides/parsed.h"
#include "overrides/tables.h"

using namespace socom;

namespace {

// Which of the disc's own entries fail the check at the start, by type: an override of one of those is not refused for failing it too.
int parseDisc(const char *image) {
	const auto opened = overrides::open(image, overrides::Choice{.off = true});
	if (!opened) {
		std::fprintf(stderr, "%s\n", opened.error().message.c_str());
		return 1;
	}
	std::map<std::string, std::pair<int, int>> counts;  // read, failed
	std::map<std::string, std::pair<int, int>> tables;  // the same, other
	for (const auto &[key, file] : opened->tree->entries()) {
		if (file.directory || !key.ends_with(".zdb")) {
			continue;
		}
		formats::FileSource source(*opened->tree, file);
		const auto zdb = formats::Zdb::open(source);
		if (!zdb) {
			std::printf("%s: %s\n", file.path.c_str(), zdb.error().message.c_str());
			continue;
		}
		for (const formats::ZdbEntry &entry : zdb->entries()) {
			// A table with no keys put in is written back as it was.
			if (!entry.dependency && overrides::isTable(entry.typeName())) {
				const auto data = zdb->load(entry);
				const auto again = data ? overrides::putKeys(entry.typeName(), *data, {}) : std::unexpected(data.error().message);
				auto &[same, other] = tables[std::string(entry.typeName())];
				++(again && *again == *data ? same : other);
				if (!again || *again != *data) {
					std::printf("not written back as it was: %s %s.%s\n", file.path.c_str(), entry.name.c_str(), std::string(entry.typeName()).c_str());
				}
			}
			if (entry.dependency || !overrides::parsable(entry.typeName())) {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto read = data ? overrides::parse(entry.typeName(), *data) : std::unexpected(data.error().message);
			auto &[good, bad] = counts[std::string(entry.typeName())];
			++(read ? good : bad);
			if (!read) {
				std::printf("fails: %s %s.%s: %s\n", file.path.c_str(), entry.name.c_str(), std::string(entry.typeName()).c_str(), read.error().c_str());
			}
		}
	}
	for (const auto &[type, count] : counts) {
		std::printf("%s: %d read, %d fail\n", type.c_str(), count.first, count.second);
	}
	int other = 0;
	for (const auto &[type, count] : tables) {
		std::printf("%s as a table: %d written back the same, %d not\n", type.c_str(), count.first, count.second);
		other += count.second;
	}
	return other == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc == 3 && std::string_view(argv[2]) == "--parse-disc") {
		return parseDisc(argv[1]);
	}
	overrides::Choice choice;
	bool good = argc >= 2;
	for (int i = 2; good && i < argc; ++i) {
		good = overrides::take(choice, argc, argv, i);
	}
	if (!good) {
		std::fprintf(stderr, "usage: disc_overrides IMAGE %s\n       disc_overrides IMAGE --parse-disc: which of the disc's own entries fail the check at the start, and that tables are written back the same\n", overrides::kOptions);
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
