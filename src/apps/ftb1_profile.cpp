#include "ftb1_profile.h"

#include <zlib.h>

#include <fstream>

namespace socom::apps {

namespace {

constexpr std::uint32_t kMagic = 0x31464F53;  // "SOF1"
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kLongestDisc = 64, kLargest = 1u << 16;

void put(std::vector<std::byte> &out, std::uint32_t value, std::size_t size) {
	for (std::size_t i = 0; i < size; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

void put(std::vector<std::byte> &out, const std::string &text) {
	put(out, static_cast<std::uint32_t>(text.size()), 2);
	for (const char c : text) {
		out.push_back(static_cast<std::byte>(c));
	}
}

std::uint32_t checksum(std::span<const std::byte> bytes) {
	return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(bytes.data()), bytes.size()));
}

// Little-endian numbers and texts of a length, each read checked: one past the end leaves it not good and gives 0 or nothing.
struct Reader {
	std::span<const std::byte> bytes;
	std::size_t at = 0;
	bool good = true;

	std::uint32_t number(std::size_t size) {
		if (!good || bytes.size() - at < size) {
			good = false;
			return 0;
		}
		std::uint32_t out = 0;
		for (std::size_t i = 0; i < size; ++i) {
			out |= std::to_integer<std::uint32_t>(bytes[at + i]) << (8 * i);
		}
		at += size;
		return out;
	}
	std::string text(std::size_t longest) {
		const std::size_t size = number(2);
		if (!good || size > longest || bytes.size() - at < size) {
			good = false;
			return {};
		}
		std::string out(reinterpret_cast<const char *>(bytes.data() + at), size);
		at += size;
		return out;
	}
};

}  // namespace

std::vector<std::byte> saveFtb1Profile(const Ftb1Profile &profile, const std::string &disc) {
	std::vector<std::byte> out;
	put(out, kMagic, 4);
	put(out, kVersion, 4);
	put(out, disc);
	put(out, static_cast<std::uint32_t>(profile.lines.size()), 2);
	for (const auto &[variable, line] : profile.lines) {
		put(out, variable, 4);
		put(out, line);
	}
	put(out, checksum(out), 4);
	return out;
}

std::expected<Ftb1Profile, std::string> loadFtb1Profile(std::span<const std::byte> bytes, const std::string &disc) {
	constexpr std::size_t kLeast = 12;
	if (bytes.size() < kLeast || Reader{bytes}.number(4) != kMagic) {
		return std::unexpected("not a kept profile of Fireteam Bravo");
	}
	// Before the checksum: one of another version is whole, only not for this program.
	Reader in{bytes.first(bytes.size() - 4)};
	in.number(4);
	if (const std::uint32_t version = in.number(4); version != kVersion) {
		return std::unexpected("kept by version " + std::to_string(version) + ", this is " + std::to_string(kVersion));
	}
	if (Reader{bytes.last(4)}.number(4) != checksum(bytes.first(bytes.size() - 4))) {
		return std::unexpected("damaged");
	}
	const std::string of = in.text(kLongestDisc);
	if (in.good && of != disc) {
		return std::unexpected("of disc " + of + ", not of " + disc);
	}
	Ftb1Profile out;
	const std::size_t count = in.number(2);
	in.good = in.good && count <= Ftb1Profile::kMostLines;
	for (std::size_t i = 0; in.good && i < count; ++i) {
		const std::uint32_t variable = in.number(4);
		std::string line = in.text(Ftb1Profile::kLongestLine);
		// In order and once each, as they are written.
		in.good = in.good && (out.lines.empty() || out.lines.rbegin()->first < variable);
		out.lines.emplace(variable, std::move(line));
	}
	if (!in.good || in.at != in.bytes.size()) {
		return std::unexpected("damaged");
	}
	return out;
}

std::expected<std::optional<Ftb1Profile>, std::string> readFtb1Profile(const std::filesystem::path &file, const std::string &disc) {
	std::error_code error;
	if (!std::filesystem::exists(file, error)) {
		return error ? std::expected<std::optional<Ftb1Profile>, std::string>(std::unexpected(error.message())) : std::nullopt;
	}
	const std::uintmax_t size = std::filesystem::file_size(file, error);
	if (error || size > kLargest) {
		return std::unexpected(error ? error.message() : "too large");
	}
	std::vector<std::byte> bytes(size);
	std::ifstream in(file, std::ios::binary);
	if (!in.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(size))) {
		return std::unexpected("cannot read");
	}
	auto profile = loadFtb1Profile(bytes, disc);
	if (!profile) {
		return std::unexpected(profile.error());
	}
	return std::move(*profile);
}

std::expected<void, std::string> writeFtb1Profile(const std::filesystem::path &file, const Ftb1Profile &profile, const std::string &disc) {
	if (profile.lines.size() > Ftb1Profile::kMostLines || disc.size() > kLongestDisc) {
		return std::unexpected("more than a profile holds");
	}
	for (const auto &[variable, line] : profile.lines) {
		if (line.size() > Ftb1Profile::kLongestLine) {
			return std::unexpected("a line longer than a profile holds");
		}
	}
	const std::vector<std::byte> bytes = saveFtb1Profile(profile, disc);
	std::error_code error;
	std::filesystem::create_directories(file.parent_path(), error);
	if (error) {
		return std::unexpected(file.parent_path().string() + ": " + error.message());
	}
	auto temporary = file;
	temporary += ".new";
	{
		std::ofstream out(temporary, std::ios::binary);
		out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		if (!out.flush()) {
			return std::unexpected("cannot write " + temporary.string());
		}
	}
	std::filesystem::rename(temporary, file, error);
	return error ? std::expected<void, std::string>(std::unexpected(error.message())) : std::expected<void, std::string>{};
}

}  // namespace socom::apps
