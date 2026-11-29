#include <cstdio>

#include "cache/cache_key.h"

using socom::cache::CacheKey;

int main() {
	const CacheKey base{"abc", {"tex", 1}, "mips"};
	const CacheKey different[] = {
		{"abd", {"tex", 1}, "mips"},
		{"abc", {"mesh", 1}, "mips"},
		{"abc", {"tex", 2}, "mips"},
		{"abc", {"tex", 1}, ""},
		// Same characters, split differently between fields.
		{"ab", {"ctex", 1}, "mips"},
	};
	int failures = 0;
	if (base.canonical() != CacheKey{"abc", {"tex", 1}, "mips"}.canonical()) {
		std::fprintf(stderr, "equal keys differ\n");
		++failures;
	}
	for (const CacheKey &other : different) {
		if (other.canonical() == base.canonical()) {
			std::fprintf(stderr, "collision: %s\n", other.canonical().c_str());
			++failures;
		}
	}
	return failures == 0 ? 0 : 1;
}
