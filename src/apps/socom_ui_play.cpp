// Plays movies of the interface without a window, for tools/harness/compare_ui_play.py.
//
// SCRIPT is a text file, read line by line:
//     host PREFIX            names that start with it and _ are the program's
//     give NAME VALUE        what one of those is
//     open MOVIE             its name without .swf. From the next step on it plays, after those that are open
//     step BITS              one frame of all, with conditions as a hexadecimal number
// After each step, for each movie: "frame" and its name, then one line for each draw as in socom_ui_shot, "call" for each call and "set" for each
// of the program's variables that the movie sets.
#include <zlib.h>

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include "assets/interface.h"
#include "ui/player.h"

using namespace socom;

namespace {

class ScriptHost final : public ui::Host {
public:
	std::set<std::string> prefixes;
	std::map<std::string, std::string> given;

	std::optional<ui::Value> get(std::string_view name) const override {
		if (!owns(name)) {
			return std::nullopt;
		}
		const auto found = given.find(std::string(name));
		return found == given.end() ? ui::Value{std::string{}} : ui::Value{found->second};
	}
	bool set(std::string_view name, const ui::Value &value) override {
		if (!owns(name)) {
			return false;
		}
		given[std::string(name)] = ui::toText(value);
		std::printf("set %.*s %s\n", static_cast<int>(name.size()), name.data(), ui::toText(value).c_str());
		return true;
	}
	void call(std::string_view command, std::string_view argument) override {
		std::printf("call %.*s %.*s\n", static_cast<int>(command.size()), command.data(), static_cast<int>(argument.size()), argument.data());
	}

private:
	bool owns(std::string_view name) const {
		const std::size_t end = name.find('_');
		return end != std::string_view::npos && prefixes.contains(std::string(name.substr(0, end)));
	}
};

int fail(const std::string &what) {
	std::fprintf(stderr, "%s\n", what.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 4) {
		return fail("usage: socom_ui_play IMAGE LIBRARY SCRIPT");
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		return fail(tree.error().message);
	}
	const auto entry = assets::loadMovies(*tree, argv[2]);
	const auto texts = assets::loadTexts(*tree);
	if (!entry || !texts) {
		return fail((!entry ? entry.error() : texts.error()).message);
	}
	std::ifstream script(argv[3]);
	if (!script) {
		return fail("no such script");
	}
	struct Open {
		std::string name;
		ui::Player player;
		ui::PlayerState state;
	};
	std::vector<Open> open;
	ScriptHost host;
	std::string line;
	while (std::getline(script, line)) {
		std::istringstream words(line);
		std::string kind, what, value;
		words >> kind >> what;
		words.get();
		std::getline(words, value);
		if (kind == "host") {
			host.prefixes.insert(what);
		} else if (kind == "give") {
			host.given[what] = value;
		} else if (kind == "open") {
			const std::string name = what + ".swf";
			const auto hash = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(name.data()), name.size()));
			const auto movie = std::ranges::find(entry->movies, hash, &formats::Movie::hash);
			if (movie == entry->movies.end()) {
				return fail("no movie " + what);
			}
			open.push_back({what, ui::Player(*entry, *movie, &*texts), {}});
		} else if (kind == "step") {
			const auto pressed = static_cast<std::uint32_t>(std::stoul(what, nullptr, 16));
			for (auto &[name, player, state] : open) {
				player.step(state, pressed, host);
				// What is saved has to come back as it was.
				const auto again = player.load(player.save(state));
				if (!again || *again != state) {
					return fail(name + ": the state did not come back: " + (again ? std::string("it differs") : again.error()));
				}
			}
			for (auto &[name, player, state] : open) {
				std::printf("frame %s\n", name.c_str());
				const auto draws = player.draw(state, host);
				if (!draws) {
					return fail(draws.error().message);
				}
				for (const ui::Draw &draw : *draws) {
					std::printf("%d %d %d %d %d", draw.texture ? static_cast<int>(*draw.texture) : -1, draw.color[0], draw.color[1], draw.color[2],
								draw.color[3]);
					for (const ui::Vertex &v : draw.vertices) {
						std::printf(" %.3f %.3f", static_cast<double>(v.x), static_cast<double>(v.y));
					}
					std::printf("\n");
				}
			}
		} else {
			return fail("script: " + line);
		}
	}
	for (const auto &[name, player, state] : open) {
		std::printf("problems %s %u\n", name.c_str(), state.problems);
	}
	return 0;
}
