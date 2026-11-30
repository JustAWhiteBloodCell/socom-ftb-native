// Parses the scripts of every ZANM entry on a disc, and runs each of them for some time, with nothing behind them.
#include <cstdio>
#include <map>

#include "formats/zdb.h"
#include "script/runner.h"

using namespace socom;

namespace {

class Nothing final : public script::Machine {
public:
	std::size_t commands = 0;
	Done run(script::State &, const formats::Script &, const formats::Command &) override {
		++commands;
		return Done::Yes;
	}
	bool test(script::State &, const formats::Script &, const formats::Command &) override { return false; }
};

}  // namespace

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_scripts IMAGE\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	std::map<std::string, int> refused;
	std::size_t entries = 0, scripts = 0, problems = 0;
	Nothing nothing;
	for (const auto &[key, file] : tree->entries()) {
		if (!key.ends_with(".zdb")) {
			continue;
		}
		formats::FileSource source(*tree, file);
		const auto zdb = formats::Zdb::open(source);
		if (!zdb) {
			++refused[zdb.error().message];
			continue;
		}
		for (const formats::ZdbEntry &entry : zdb->entries()) {
			if (entry.typeName() != "ZANM") {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto program = data ? formats::parseProgram(*data) : std::unexpected(data.error());
			if (!program) {
				++refused[file.path + ": " + program.error().message];
				continue;
			}
			++entries;
			scripts += program->scripts.size();
			const script::Runner runner(*program);
			for (const formats::Script &one : program->scripts) {
				script::State state;
				runner.start(state, one.name);
				for (int i = 0; i < 30; ++i) {
					runner.step(state, nothing);
				}
				problems += state.problems;
			}
		}
	}
	for (const auto &[why, count] : refused) {
		std::printf("refused %d: %s\n", count, why.c_str());
	}
	std::printf("%zu entries, %zu scripts, %zu commands left to others, %zu problems\n", entries, scripts, nothing.commands, problems);
	return refused.empty() && entries > 0 ? 0 : 1;
}
