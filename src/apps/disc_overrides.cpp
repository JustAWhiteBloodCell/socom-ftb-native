// Lists the overrides of a disc and what became of them.
#include <algorithm>
#include <cstdio>

#include <map>

#include <filesystem>
#include <optional>

#include "dsl/project.h"
#include "formats/zdb.h"
#include "overrides/archive.h"
#include "overrides/open.h"
#include "overrides/parsed.h"
#include "overrides/tables.h"

using namespace socom;
namespace fs = std::filesystem;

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
	int zars = 0, zarsOther = 0;
	for (const auto &[key, file] : opened->tree->entries()) {
		// A ZAR made anew with nothing in place of its entries is the disc's, byte for byte.
		if (!file.directory && key.ends_with(".zar")) {
			const overrides::Reader base = [&](std::uint64_t offset, std::span<std::byte> out) { return opened->tree->read(file, offset, out); };
			const auto made = overrides::ComposedZar::compose(base, file.size, {});
			std::vector<std::byte> disc(file.size), again(made ? made->size() : 0);
			const bool same = made && base(0, disc) && made->read(base, {}, 0, again) && again == disc;
			++(same ? zars : zarsOther);
			if (!same) {
				std::printf("not made again the same: %s%s\n", file.path.c_str(), made ? "" : (": " + made.error()).c_str());
			}
			continue;
		}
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
	std::printf("ZAR made again: %d the same, %d not\n", zars, zarsOther);
	return other == 0 && zarsOther == 0 ? 0 : 1;
}

// The disc's file that a row's path is, or is an entry below. Null for a file that the disc does not have.
const vfs::Entry *discFileOf(const vfs::Tree &disc, const std::string &path) {
	for (std::size_t end = path.find('/'); ; end = path.find('/', end + 1)) {
		const vfs::Entry *found = disc.find(path.substr(0, end));
		if (found == nullptr || !found->directory) {
			return found;
		}
		if (end == std::string::npos) {
			return nullptr;
		}
	}
}

// Writes each file of the disc that the overrides change, whole as the overlay serves it, into folder by its path, and prints
// a line for each: its place and size on the disc, the size it has now, and its path. For a copy of the disc with them in
// place (docs/design/overrides.md, section 8). Files that the disc does not have, or that are removed, cannot be put in
// such a copy, and fail it.
int compose(const char *image, const overrides::Opened &opened, const fs::path &folder) {
	if (dsl::inWorkTree(folder)) {
		std::fprintf(stderr, "%s is in a git work tree, where what is made from a disc may not go\n", folder.string().c_str());
		return 1;
	}
	if (std::ranges::any_of(opened.rows, [](const overrides::Row &row) { return row.what == overrides::Row::What::Refused; })) {
		for (const std::string &line : overrides::describe(opened)) {
			std::fprintf(stderr, "%s\n", line.c_str());
		}
		std::fprintf(stderr, "a set is refused, so nothing is composed\n");
		return 1;
	}
	// The disc alone, to find where the changed files are on it.
	const auto plain = overrides::open(image, overrides::Choice{.off = true});
	if (!plain) {
		std::fprintf(stderr, "%s\n", plain.error().message.c_str());
		return 1;
	}
	std::map<std::string, const vfs::Entry *> changed;  // the disc's, by key
	for (const overrides::Row &row : opened.rows) {
		if (row.path.empty() || (row.what != overrides::Row::What::Replaced && row.what != overrides::Row::What::Added && row.what != overrides::Row::What::Removed)) {
			continue;
		}
		const vfs::Entry *file = discFileOf(*plain->tree, row.path);
		if (file == nullptr || (row.what == overrides::Row::What::Added && vfs::keyOf(file->path) == vfs::keyOf(row.path))) {
			std::fprintf(stderr, "%s: a file that the disc does not have cannot go into a copy of it\n", row.path.c_str());
			return 1;
		}
		changed.emplace(vfs::keyOf(file->path), file);
	}
	std::error_code error;
	for (const auto &[key, own] : changed) {
		const vfs::Entry *file = opened.tree->find(own->path);
		if (file == nullptr || file->directory) {
			std::fprintf(stderr, "%s: a file that is removed cannot be left out of a copy of the disc\n", own->path.c_str());
			return 1;
		}
		std::vector<std::byte> bytes(file->size);
		if (const auto read = opened.tree->read(*file, 0, bytes); !read) {
			std::fprintf(stderr, "%s: %s\n", file->path.c_str(), read.error().message.c_str());
			return 1;
		}
		const fs::path target = folder / own->path;
		fs::create_directories(target.parent_path(), error);
		std::FILE *out = std::fopen(target.string().c_str(), "wb");
		const bool written = out != nullptr && std::fwrite(bytes.data(), 1, bytes.size(), out) == bytes.size();
		if (out != nullptr && std::fclose(out) != 0) {
			std::fprintf(stderr, "%s: cannot be written\n", target.string().c_str());
			return 1;
		}
		if (!written) {
			std::fprintf(stderr, "%s: cannot be written\n", target.string().c_str());
			return 1;
		}
		std::printf("%llu %llu %llu %s\n", static_cast<unsigned long long>(own->offset), static_cast<unsigned long long>(own->size), static_cast<unsigned long long>(bytes.size()), own->path.c_str());
	}
	return 0;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc == 3 && std::string_view(argv[2]) == "--parse-disc") {
		return parseDisc(argv[1]);
	}
	overrides::Choice choice;
	std::optional<fs::path> into;
	bool good = argc >= 2;
	for (int i = 2; good && i < argc; ++i) {
		if (std::string_view(argv[i]) == "--compose" && i + 1 < argc) {
			into = argv[++i];
			continue;
		}
		good = overrides::take(choice, argc, argv, i);
	}
	if (!good) {
		std::fprintf(stderr, "usage: disc_overrides IMAGE %s [--compose DIR]\n       disc_overrides IMAGE --parse-disc: which of the disc's own entries fail the check at the start, and that tables are written back the same\n  --compose DIR: writes the disc's files that the overrides change, as they are with them, into DIR, and a line for each: place on the disc, size there, size now, path\n", overrides::kOptions);
		return 2;
	}
	const auto opened = overrides::open(argv[1], choice);
	if (!opened) {
		std::fprintf(stderr, "%s\n", opened.error().message.c_str());
		return 1;
	}
	if (into) {
		return compose(argv[1], *opened, *into);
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
