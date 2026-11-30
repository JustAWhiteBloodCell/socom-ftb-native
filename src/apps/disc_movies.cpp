// Parses every library of movies and the table of texts on a disc, decodes their textures, draws every frame of every movie,
// and plays every movie for some time with buttons pressed, giving it nothing of the program's.
#include <cstdio>
#include <map>

#include "formats/texts.h"
#include "formats/zdb.h"
#include "ui/player.h"

using namespace socom;

namespace {

class NoHost final : public ui::Host {
public:
	std::size_t calls = 0;
	std::optional<ui::Value> get(std::string_view) const override { return std::nullopt; }
	bool set(std::string_view, const ui::Value &) override { return false; }
	void call(std::string_view, std::string_view) override { ++calls; }
};

}  // namespace

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_movies IMAGE\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	std::map<std::string, int> refused;
	std::vector<std::pair<std::string, formats::MovieLibrary>> libraries;
	std::optional<formats::Texts> texts;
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
			const bool movies = entry.typeName() == "FSHl";
			if (!movies && entry.typeName() != "LOCZ") {
				continue;
			}
			const auto data = zdb->load(entry);
			if (!data) {
				++refused[data.error().message];
				continue;
			}
			if (!movies) {
				auto parsed = formats::Texts::parse(*data);
				if (parsed) {
					texts = std::move(*parsed);
				} else {
					++refused[parsed.error().message];
				}
				continue;
			}
			auto library = formats::parseMovies(*data);
			if (!library) {
				++refused[library.error().message];
				continue;
			}
			for (const formats::TextureRange &range : library->textures) {
				const auto record = std::span<const std::byte>(*data).subspan(range.offset, range.size);
				const auto texture = formats::parseTexture(record);
				const auto pixels = texture ? formats::decodePixels(*texture, record) : std::unexpected(texture.error());
				if (!pixels) {
					++refused[pixels.error().message];
				}
			}
			libraries.emplace_back(file.path, std::move(*library));
		}
	}
	for (const auto &[path, library] : libraries) {
		std::size_t frames = 0, draws = 0, most = 0;
		for (const formats::Movie &movie : library.movies) {
			for (std::uint16_t frame = 0; frame < movie.main.frames; ++frame) {
				const auto drawn = ui::drawStill(library, movie, texts ? &*texts : nullptr, {frame, {}, {}});
				if (!drawn) {
					++refused[drawn.error().message];
					continue;
				}
				++frames;
				draws += drawn->size();
				most = std::max(most, drawn->size());
			}
		}
		std::printf("%s: %zu movies, %zu textures, %zu fonts; %zu frames with %zu draws, at most %zu\n", path.c_str(), library.movies.size(),
					library.textures.size(), library.fonts.size(), frames, draws, most);
	}
	for (const auto &[path, library] : libraries) {
		std::uint32_t problems = 0;
		NoHost host;
		for (const formats::Movie &movie : library.movies) {
			const ui::Player player(library, movie, texts ? &*texts : nullptr);
			ui::PlayerState state;
			for (std::uint32_t step = 0; step < 400; ++step) {
				// Each condition in turn, with pauses.
				player.advance(state);
				const auto drawn = player.draw(state, host);
				if (!drawn) {
					++refused[drawn.error().message];
				}
				player.act(state, step % 10 == 5 ? 1u << (step / 10 % 13) : 0, host);
			}
			if (const auto again = player.load(player.save(state)); !again || *again != state) {
				++refused["a state that did not come back"];
			}
			problems += state.problems;
		}
		std::printf("%s: played with %zu calls and %u problems\n", path.c_str(), host.calls, problems);
		if (problems != 0) {
			++refused["problems of code"];
		}
	}
	std::printf("%zu texts\n", texts ? texts->size() : 0);
	for (const auto &[reason, count] : refused) {
		std::fprintf(stderr, "refused %d: %s\n", count, reason.c_str());
	}
	return refused.empty() ? 0 : 1;
}
