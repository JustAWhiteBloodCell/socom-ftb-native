// Loads every model entry of a disc through the asset library and prints counts.
#include <cstdio>

#include "assets/library.h"
#include "game/open.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 3) {
		std::fprintf(stderr, "usage: disc_models IMAGE CACHE_DIRECTORY\n");
		return 2;
	}
	auto store = cache::Store::open(argv[2]);
	if (!store) {
		std::fprintf(stderr, "%s\n", store.error().c_str());
		return 1;
	}
	auto library = game::openLibrary(argv[1], std::move(*store));
	if (!library) {
		std::fprintf(stderr, "%s\n", library.error().message.c_str());
		return 1;
	}
	std::map<std::string, int> refused;
	std::size_t models = 0, meshes = 0, triangles = 0, textures = 0, missing = 0, other = 0, placements = 0, objects = 0, hidden = 0, moving = 0;
	for (const std::string &file : (*library)->files()) {
		const auto entries = (*library)->entries(file);
		if (!entries) {
			++refused[entries.error().message];
			continue;
		}
		for (const assets::EntryInfo &entry : *entries) {
			const auto asset = (*library)->load(file, entry.index);
			if (!asset) {
				++refused[asset.error().message];
				continue;
			}
			++models;
			meshes += asset->meshes;
			triangles += asset->model.indices.size() / 3;
			textures += asset->textures.size();
			missing += asset->missingTextures;
			other += asset->model.otherPrimitives;
			placements += asset->placements;
			for (const convert::Model::Batch &batch : asset->model.batches) {
				moving += batch.material.scroll != std::array<float, 2>{} ? 1u : 0u;
			}
			objects += asset->objects;
			hidden += asset->hidden;
			for (const auto &[reason, count] : asset->refused) {
				refused[reason] += count;
			}
		}
	}
	const cache::Store &used = (*library)->store();
	std::printf("%zu models, %zu meshes, %zu triangles, %zu textures, %zu missing, %zu line or point draws left out\n", models,
				meshes, triangles, textures, missing, other);
	std::printf("%zu placements, %zu objects, %zu hidden, %zu batches with a moving texture\n", placements, objects, hidden, moving);
	std::printf("cache: %zu hits, %zu misses\n", used.hits(), used.misses());
	for (const auto &[reason, count] : refused) {
		std::printf("refused %d: %s\n", count, reason.c_str());
	}
	return 0;
}
