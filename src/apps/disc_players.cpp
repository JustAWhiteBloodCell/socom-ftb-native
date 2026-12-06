// Dresses the player of every mission of a disc and looks for where it starts.
#include <cstdio>

#include "assets/library.h"
#include "game/open.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_players IMAGE\n");
		return 2;
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory"));
	auto library = store ? game::openLibrary(argv[1], std::move(*store)) : std::unexpected(disc::Error{disc::ErrorCode::Unsupported, store.error()});
	if (!library) {
		std::fprintf(stderr, "%s\n", library.error().message.c_str());
		return 1;
	}
	int players = 0, starts = 0;
	for (const std::string &file : (*library)->files()) {
		const auto entries = (*library)->entries(file);
		if (!entries || entries->empty() || entries->front().type != "ISLE") {
			continue;
		}
		const auto player = (*library)->player(file);
		const auto start = (*library)->start(file);
		std::printf("%s: ", file.c_str());
		if (!player) {
			std::printf("%s\n", player.error().code == disc::ErrorCode::Unsupported ? "no player" : player.error().message.c_str());
			continue;
		}
		++players;
		std::size_t carried = 0, held = 0;
		for (const assets::Piece &piece : player->pieces) {
			carried += piece.carried ? 1u : 0u;
			held += piece.carried && piece.carried->held ? 1u : 0u;
		}
		std::printf("%zu pieces, %zu carried, %zu of them held, %zu vertices, %zu textures, %zu missing", player->pieces.size(), carried, held, player->model.vertices.size(),
					player->textures.size(), player->missingTextures);
		for (const auto &[what, count] : player->refused) {
			std::printf(", %d times \"%s\"", count, what.c_str());
		}
		if (start && *start) {
			++starts;
			const formats::Placing &at = **start;
			std::printf(", starts at %.2f %.2f %.2f heading %.3f", static_cast<double>(at.position[0]), static_cast<double>(at.position[1]), static_cast<double>(at.position[2]),
						static_cast<double>(at.heading));
		} else {
			std::printf(", %s", start ? "no start" : start.error().message.c_str());
		}
		std::printf("\n");
	}
	std::printf("%d players, %d starts\n", players, starts);
	return 0;
}
