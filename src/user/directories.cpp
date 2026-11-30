#include "user/directories.h"

#include <cstdlib>

namespace socom::user {

namespace {

std::optional<std::filesystem::path> below(const char *variable, const char *rest) {
	const char *value = std::getenv(variable);
	if (value == nullptr || !std::filesystem::path(value).is_absolute()) {
		return std::nullopt;
	}
	return std::filesystem::path(value) / rest;
}

#ifndef _WIN32
std::optional<std::filesystem::path> either(const std::optional<std::filesystem::path> &first, const std::optional<std::filesystem::path> &second) {
	return first ? first : second;
}
#endif

}  // namespace

#if defined(_WIN32)
std::optional<std::filesystem::path> cacheDirectory() { return below("LOCALAPPDATA", "socom-me/cache"); }
std::optional<std::filesystem::path> dataDirectory() { return below("LOCALAPPDATA", "socom-me/data"); }
#elif defined(__APPLE__)
std::optional<std::filesystem::path> cacheDirectory() { return either(below("XDG_CACHE_HOME", "socom-me"), below("HOME", "Library/Caches/socom-me")); }
std::optional<std::filesystem::path> dataDirectory() {
	return either(below("XDG_DATA_HOME", "socom-me"), below("HOME", "Library/Application Support/socom-me"));
}
#else
std::optional<std::filesystem::path> cacheDirectory() { return either(below("XDG_CACHE_HOME", "socom-me"), below("HOME", ".cache/socom-me")); }
std::optional<std::filesystem::path> dataDirectory() { return either(below("XDG_DATA_HOME", "socom-me"), below("HOME", ".local/share/socom-me")); }
#endif

}  // namespace socom::user
