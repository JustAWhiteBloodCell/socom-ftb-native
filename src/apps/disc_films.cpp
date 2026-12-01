// Decodes the films of a disc, all of them or one, without showing them.
#include <cstdio>
#include <cstdlib>

#include "audio/stream_decoder.h"
#include "film/player.h"
#include "vfs/iso9660.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2 && argc != 4) {
		std::fprintf(stderr, "usage: disc_films IMAGE [FILM SECONDS]\n  FILM is any part of its path: so much of it is decoded, and not only its first pictures.\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	const double seconds = argc == 4 ? std::strtod(argv[3], nullptr) : 2;
	int films = 0, bad = 0;
	for (const auto &[key, file] : tree->entries()) {
		if (!key.ends_with(".pmf") || (argc == 4 && !file.path.contains(argv[2]))) {
			continue;
		}
		++films;
		std::vector<std::byte> bytes(static_cast<std::size_t>(file.size));
		const auto read = tree->read(file, 0, bytes);
		auto film = read ? formats::parseFilm(bytes) : std::unexpected(read.error());
		if (!film) {
			std::printf("%s: %s\n", file.path.c_str(), film.error().message.c_str());
			++bad;
			continue;
		}
		const auto shared = std::make_shared<const formats::Film>(std::move(*film));
		auto player = film::Player::create(shared);
		if (!player) {
			std::printf("%s\n", player.error().message.c_str());
			return 1;
		}
		std::size_t pictures = 0;
		constexpr double kStep = 1 / 60.0;
		for (double time = 0; time < seconds && !player->done(); time += kStep) {
			pictures += player->step(kStep) ? 1U : 0U;
		}
		// The sum of all bytes of the last picture, to see that there is something in it.
		std::uint64_t sum = 0;
		for (const std::uint8_t byte : player->picture().rgba) {
			sum += byte;
		}
		std::uint32_t lost = 0;
		if (shared->stream.frames > 0) {
			if (auto decoder = audio::StreamDecoder::create(shared->stream)) {
				std::vector<float> out;
				for (std::uint64_t i = 0; i < shared->stream.frames; ++i) {
					out.clear();
					lost += (*decoder)->decode(std::span(shared->sound).subspan(static_cast<std::size_t>(i) * shared->stream.frameSize, shared->stream.frameSize), out) ? 0U : 1U;
				}
			}
		}
		bad += player->problems() > 0 || lost > 0 || pictures == 0 ? 1 : 0;
		std::printf("%s: %zu units, %llu frames of sound; %zu pictures of %u by %u, last of %.1f on average, %u not decoded; %u frames of sound not decoded\n", file.path.c_str(), shared->units.size(),
					static_cast<unsigned long long>(shared->stream.frames), pictures, player->picture().width, player->picture().height,
					player->picture().rgba.empty() ? 0.0 : static_cast<double>(sum) / static_cast<double>(player->picture().rgba.size()), player->problems(), lost);
	}
	std::printf("%d films, %d with something wrong\n", films, bad);
	return films == 0 || bad > 0 ? 1 : 0;
}
