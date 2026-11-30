#pragma once

#include <filesystem>
#include <optional>

namespace socom::user {

// Where this system keeps what programs can make again, and what players made. Nothing if the environment does not say.
// Linux: XDG_CACHE_HOME and XDG_DATA_HOME, or .cache and .local/share in the home directory. macOS: the same variables,
// or Caches and Application Support in its Library. Windows: LOCALAPPDATA.
[[nodiscard]] std::optional<std::filesystem::path> cacheDirectory();
[[nodiscard]] std::optional<std::filesystem::path> dataDirectory();

}  // namespace socom::user
