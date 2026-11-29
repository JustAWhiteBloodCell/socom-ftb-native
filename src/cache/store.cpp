#include "cache/store.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <random>
#include <system_error>

#include "cache/sha256.h"

namespace socom::cache {

namespace fs = std::filesystem;

namespace {

// File: magic, SHA-256 of the rest, key length, converter name length, converter version, data length (all
// little-endian), key, converter name, data. The name and version are there so that prune needs no key.
constexpr std::array<std::uint8_t, 8> kMagic{'S', 'O', 'C', 'C', 'A', 'C', 'H', '1'};
constexpr std::size_t kDigestAt = kMagic.size();
constexpr std::size_t kBodyAt = kDigestAt + sizeof(Digest);
constexpr std::size_t kFixed = kBodyAt + 4 + 4 + 4 + 8;
constexpr char kExtension[] = ".asset";
constexpr char kTemporary[] = ".tmp";

void put(Bytes &out, std::uint64_t value, std::size_t bytes) {
	for (std::size_t i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

std::uint64_t get(std::span<const std::byte> bytes, std::size_t at, std::size_t count) {
	std::uint64_t value = 0;
	for (std::size_t i = 0; i < count; ++i) {
		value |= std::to_integer<std::uint64_t>(bytes[at + i]) << (8 * i);
	}
	return value;
}

std::span<const std::byte> bytesOf(std::string_view text) { return std::as_bytes(std::span(text)); }

std::string textOf(std::span<const std::byte> bytes) { return {reinterpret_cast<const char *>(bytes.data()), bytes.size()}; }

bool startsLikeOurs(std::span<const std::byte> bytes) {
	return bytes.size() >= kFixed && std::ranges::equal(bytes.first(kMagic.size()), std::as_bytes(std::span(kMagic)));
}

constexpr int kOpenAttempts = 10;

std::optional<Bytes> readUpTo(const fs::path &path, std::uint64_t limit) {
	std::ifstream file;
	// On a shared folder, looking at or opening a file fails (ESTALE) if it is replaced meanwhile. Trying again
	// finds the new one.
	for (int attempt = 0; attempt < kOpenAttempts && !file.is_open(); ++attempt) {
		std::error_code ec;
		const fs::file_type type = fs::status(path, ec).type();
		if (type == fs::file_type::none) {
			continue;  // an error that does not say what is there
		}
		// Opening a directory can succeed.
		if (type != fs::file_type::regular) {
			return std::nullopt;
		}
		file.clear();
		// The size is taken of what was opened: another process may put a different file at this path at any time.
		file.open(path, std::ios::binary | std::ios::ate);
	}
	const std::streamoff size = file.is_open() ? static_cast<std::streamoff>(file.tellg()) : -1;
	if (size < 0) {
		return std::nullopt;
	}
	Bytes bytes(static_cast<std::size_t>(std::min<std::uint64_t>(static_cast<std::uint64_t>(size), limit)));
	file.seekg(0);
	if (!file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
		return std::nullopt;
	}
	return bytes;
}

}  // namespace

std::expected<Store, std::string> Store::open(fs::path root) {
	std::error_code ec;
	fs::create_directories(root, ec);
	if (!fs::is_directory(root, ec)) {
		return std::unexpected("cannot use the cache directory " + root.string());
	}
	return Store(std::move(root));
}

fs::path Store::pathOf(const CacheKey &key) const {
	return root_ / (toHex(sha256(bytesOf(key.canonical()))) + kExtension);
}

std::optional<Bytes> Store::load(const CacheKey &key) const {
	const auto file = readUpTo(pathOf(key), UINT64_MAX);
	if (!file || !startsLikeOurs(*file)) {
		return std::nullopt;
	}
	const std::span<const std::byte> all(*file);
	const Digest digest = sha256(all.subspan(kBodyAt));
	if (!std::ranges::equal(all.subspan(kDigestAt, digest.size()), std::as_bytes(std::span(digest)))) {
		return std::nullopt;
	}
	// The digest holds, so the lengths are what save wrote. They are still checked: a bug must not read wild.
	const std::uint64_t keySize = get(all, kBodyAt, 4), nameSize = get(all, kBodyAt + 4, 4), dataSize = get(all, kBodyAt + 12, 8);
	if (keySize + nameSize > all.size() - kFixed || dataSize != all.size() - kFixed - keySize - nameSize) {
		return std::nullopt;
	}
	if (textOf(all.subspan(kFixed, static_cast<std::size_t>(keySize))) != key.canonical()) {
		return std::nullopt;
	}
	const auto data = all.last(static_cast<std::size_t>(dataSize));
	return Bytes(data.begin(), data.end());
}

bool Store::save(const CacheKey &key, std::span<const std::byte> data) const {
	const std::string canonical = key.canonical();
	Bytes body;
	body.reserve(kFixed + canonical.size() + key.converter.name.size() + data.size());
	put(body, canonical.size(), 4);
	put(body, key.converter.name.size(), 4);
	put(body, key.converter.version, 4);
	put(body, data.size(), 8);
	for (const auto part : {bytesOf(canonical), bytesOf(key.converter.name), data}) {
		body.insert(body.end(), part.begin(), part.end());
	}
	const Digest digest = sha256(body);

	const fs::path target = pathOf(key);
	// Unique, so that two writers of one entry never share a file.
	std::random_device random;
	fs::path temporary = target;
	temporary += "." + std::to_string(random()) + std::to_string(random()) + kTemporary;
	std::error_code ec;
	{
		std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
		const auto write = [&file](std::span<const std::byte> bytes) {
			file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		};
		write(std::as_bytes(std::span(kMagic)));
		write(std::as_bytes(std::span(digest)));
		write(body);
		file.close();
		if (!file) {
			fs::remove(temporary, ec);
			return false;
		}
	}
	fs::rename(temporary, target, ec);
	if (ec) {
		fs::remove(temporary, ec);
		return false;
	}
	return true;
}

std::size_t Store::prune(std::span<const ConverterId> current) const {
	std::size_t removed = 0;
	std::error_code ec;
	std::vector<fs::path> doomed;
	for (fs::directory_iterator it(root_, ec), end; !ec && it != end; it.increment(ec)) {
		std::error_code fileError;
		// Not through links: what they point at is not ours.
		if (it->symlink_status(fileError).type() != fs::file_type::regular) {
			continue;
		}
		const fs::path &path = it->path();
		if (path.extension() == kTemporary && path.filename().string().contains(kExtension)) {
			const auto written = fs::last_write_time(path, fileError);
			if (!fileError && fs::file_time_type::clock::now() - written > std::chrono::hours(1)) {
				doomed.push_back(path);
			}
			continue;
		}
		if (path.extension() != kExtension) {
			continue;
		}
		const auto head = readUpTo(path, kFixed);
		if (!head || !startsLikeOurs(*head)) {
			continue;
		}
		const std::uint64_t keySize = get(*head, kBodyAt, 4), nameSize = get(*head, kBodyAt + 4, 4);
		const auto start = readUpTo(path, kFixed + keySize + nameSize);
		if (nameSize > 256 || keySize > 4096 || !start || start->size() != kFixed + keySize + nameSize) {
			continue;
		}
		const std::string name = textOf(std::span<const std::byte>(*start).last(static_cast<std::size_t>(nameSize)));
		const std::uint64_t version = get(*head, kBodyAt + 8, 4);
		for (const ConverterId &converter : current) {
			if (converter.name == name && converter.version != version) {
				doomed.push_back(path);
				break;
			}
		}
	}
	for (const fs::path &path : doomed) {
		removed += fs::remove(path, ec) ? 1u : 0u;
	}
	return removed;
}

std::optional<fs::path> userCacheDirectory() {
	for (const auto &[variable, below] : {std::pair{"XDG_CACHE_HOME", ""}, std::pair{"HOME", ".cache"}}) {
		const char *value = std::getenv(variable);
		if (value != nullptr && fs::path(value).is_absolute()) {
			return fs::path(value) / below / "socom-me";
		}
	}
	return std::nullopt;
}

}  // namespace socom::cache
