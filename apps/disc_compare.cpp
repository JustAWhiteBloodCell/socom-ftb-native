// Checks that two images hold the same disc: every byte in order, then scattered unaligned reads.
#include <algorithm>
#include <cstdio>
#include <random>
#include <vector>

#include "disc/disc.h"

using namespace socom::disc;

namespace {

bool same(Disc &a, Disc &b, std::uint64_t offset, std::size_t count) {
	std::vector<std::byte> x(count);
	std::vector<std::byte> y(count);
	for (auto result : {a.read(offset, x), b.read(offset, y)}) {
		if (!result) {
			std::fprintf(stderr, "read at %llu: %s\n", static_cast<unsigned long long>(offset),
						 result.error().message.c_str());
			return false;
		}
	}
	if (x != y) {
		std::fprintf(stderr, "differs in the %zu bytes at %llu\n", count, static_cast<unsigned long long>(offset));
		return false;
	}
	return true;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 3) {
		std::fprintf(stderr, "usage: disc_compare IMAGE IMAGE\n");
		return 2;
	}
	auto a = openDisc(argv[1]);
	auto b = openDisc(argv[2]);
	for (const auto *disc : {&a, &b}) {
		if (!*disc) {
			std::fprintf(stderr, "%s\n", disc->error().message.c_str());
			return 1;
		}
	}
	const std::uint64_t size = (*a)->size();
	if (size != (*b)->size()) {
		std::fprintf(stderr, "sizes differ\n");
		return 1;
	}
	constexpr std::size_t kChunk = 1u << 20;
	for (std::uint64_t at = 0; at < size; at += kChunk) {
		if (!same(**a, **b, at, static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, size - at)))) {
			return 1;
		}
	}
	std::mt19937_64 random(1);
	for (int i = 0; i < 20000; ++i) {
		const std::uint64_t at = random() % size;
		const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(random() % 9000, size - at));
		if (!same(**a, **b, at, count)) {
			return 1;
		}
	}
	std::printf("identical: %llu bytes, 20000 scattered reads\n", static_cast<unsigned long long>(size));
	return 0;
}
