#include "campaign.h"

#include <zlib.h>

#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>

namespace socom::apps {

namespace {

constexpr std::uint32_t kMagic = 0x43554F53;  // "SOUC"
constexpr std::uint32_t kVersion = 7, kFirstVersion = 1;  // the first had neither equity nor place, the second no name, the third nothing that was bought, the fourth no strikes, the fifth no influence, the sixth no drops
constexpr std::uint32_t kMostEquity = 0xFFFFFF;
constexpr std::size_t kMost = 4096, kLongest = 64, kLargest = 1u << 20;

void put(std::vector<std::byte> &out, std::uint64_t value, std::size_t size) {
	for (std::size_t i = 0; i < size; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

void put(std::vector<std::byte> &out, const std::string &text) {
	put(out, text.size(), 4);
	for (const char c : text) {
		out.push_back(static_cast<std::byte>(c));
	}
}

void put(std::vector<std::byte> &out, const std::map<std::uint32_t, std::uint32_t> &numbers) {
	put(out, numbers.size(), 4);
	for (const auto &[name, value] : numbers) {
		put(out, name, 4);
		put(out, value, 4);
	}
}

class Reader {
public:
	explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}
	std::uint64_t number(std::size_t size) {
		std::uint64_t value = 0;
		const auto part = take(size);
		for (std::size_t i = 0; i < part.size(); ++i) {
			value |= std::to_integer<std::uint64_t>(part[i]) << (8 * i);
		}
		return value;
	}
	std::string text() {
		const std::uint64_t size = number(4);
		good = good && size <= kLongest;
		std::string out;
		for (const std::byte b : take(good ? size : 0)) {
			out.push_back(static_cast<char>(b));
		}
		return out;
	}
	std::size_t count() {
		const std::uint64_t size = number(4);
		good = good && size <= kMost;
		return good ? size : 0;
	}
	std::map<std::uint32_t, std::uint32_t> numbers() {
		std::map<std::uint32_t, std::uint32_t> out;
		for (std::size_t i = count(); good && i > 0; --i) {
			const auto name = static_cast<std::uint32_t>(number(4));
			good = out.empty() || out.rbegin()->first < name;
			out[name] = static_cast<std::uint32_t>(number(4));
		}
		return out;
	}
	bool atEnd() const { return bytes_.empty(); }
	bool good = true;

private:
	std::span<const std::byte> take(std::uint64_t size) {
		if (!good || size > bytes_.size()) {
			good = false;
			return {};
		}
		const auto out = bytes_.first(size);
		bytes_ = bytes_.subspan(size);
		return out;
	}
	std::span<const std::byte> bytes_;
};

std::uint32_t checksum(std::span<const std::byte> bytes) {
	return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(bytes.data()), bytes.size()));
}

}  // namespace

std::vector<std::byte> saveCampaign(const Campaign &campaign, const std::string &disc) {
	std::vector<std::byte> out;
	put(out, kMagic, 4);
	put(out, kVersion, 4);
	put(out, disc);
	put(out, campaign.regions);
	put(out, campaign.variables);
	put(out, campaign.options.size(), 4);
	for (const auto &[name, value] : campaign.options) {
		put(out, name);
		put(out, std::bit_cast<std::uint64_t>(value), 8);
	}
	put(out, campaign.equity, 4);
	put(out, campaign.place, 4);
	put(out, campaign.name);
	put(out, campaign.bought.size(), 4);
	for (const std::uint32_t name : campaign.bought) {
		put(out, name, 4);
	}
	put(out, campaign.strikes, 1);
	put(out, static_cast<std::uint32_t>(campaign.influence), 4);
	put(out, campaign.drops, 1);
	put(out, checksum(out), 4);
	return out;
}

std::expected<Campaign, std::string> loadCampaign(std::span<const std::byte> bytes, const std::string &disc) {
	constexpr std::size_t kLeast = 12;
	if (bytes.size() < kLeast || Reader(bytes).number(4) != kMagic) {
		return std::unexpected("not a saved campaign");
	}
	// Before the checksum: one of another version is whole, only not for this program.
	Reader in(bytes.first(bytes.size() - 4));
	in.number(4);
	const std::uint64_t version = in.number(4);
	if (version < kFirstVersion || version > kVersion) {
		return std::unexpected("saved by version " + std::to_string(version) + ", this is " + std::to_string(kVersion));
	}
	if (Reader(bytes.last(4)).number(4) != checksum(bytes.first(bytes.size() - 4))) {
		return std::unexpected("damaged");
	}
	const std::string of = in.text();
	if (in.good && of != disc) {
		return std::unexpected("of disc " + of + ", not of " + disc);
	}
	Campaign out;
	out.regions = in.numbers();
	out.variables = in.numbers();
	for (std::size_t i = in.count(); in.good && i > 0; --i) {
		std::string name = in.text();
		const double value = std::bit_cast<double>(in.number(8));
		in.good = in.good && std::isfinite(value) && (out.options.empty() || out.options.rbegin()->first < name);
		out.options[std::move(name)] = value;
	}
	if (version != kFirstVersion) {
		out.equity = static_cast<std::uint32_t>(in.number(4));
		out.place = static_cast<std::uint32_t>(in.number(4));
		in.good = in.good && out.equity <= kMostEquity;
	}
	constexpr std::uint64_t kNamed = 3;
	if (version >= kNamed) {
		out.name = in.text();
		in.good = in.good && out.name.size() <= Campaign::kLongestName;
	}
	constexpr std::uint64_t kBuys = 4;
	if (version >= kBuys) {
		const std::size_t count = in.count();
		in.good = in.good && count <= Campaign::kMostBought;
		for (std::size_t i = 0; in.good && i < count; ++i) {
			const auto name = static_cast<std::uint32_t>(in.number(4));
			in.good = in.good && (out.bought.empty() || *out.bought.rbegin() < name);
			out.bought.insert(name);
		}
	}
	constexpr std::uint64_t kStrikes = 5;
	if (version >= kStrikes) {
		out.strikes = static_cast<std::uint8_t>(in.number(1));
		in.good = in.good && out.strikes <= Campaign::kMostStrikes;
	}
	constexpr std::uint64_t kInfluences = 6;
	if (version >= kInfluences) {
		out.influence = static_cast<std::int32_t>(static_cast<std::uint32_t>(in.number(4)));
		in.good = in.good && out.influence >= -Campaign::kMostInfluence && out.influence <= Campaign::kMostInfluence;
	}
	constexpr std::uint64_t kDrops = 7;
	if (version >= kDrops) {
		out.drops = static_cast<std::uint8_t>(in.number(1));
		in.good = in.good && out.drops <= Campaign::kMostDrops;
	}
	if (!in.good || !in.atEnd()) {
		return std::unexpected("damaged");
	}
	return out;
}

std::expected<std::optional<Campaign>, std::string> readCampaign(const std::filesystem::path &file, const std::string &disc) {
	std::error_code error;
	if (!std::filesystem::exists(file, error)) {
		return error ? std::expected<std::optional<Campaign>, std::string>(std::unexpected(error.message())) : std::nullopt;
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
	auto campaign = loadCampaign(bytes, disc);
	if (!campaign) {
		return std::unexpected(campaign.error());
	}
	return std::move(*campaign);
}

std::expected<std::optional<Campaign>, std::string> readCampaign(const std::filesystem::path &file, const std::filesystem::path &older, const std::string &disc) {
	auto found = readCampaign(file, disc);
	return found && !*found ? readCampaign(older, disc) : found;
}

std::expected<void, std::string> setAside(const std::filesystem::path &file, bool whatever) {
	std::error_code error;
	if (!std::filesystem::exists(file, error)) {
		return {};
	}
	std::array<char, 8> head{};
	std::ifstream in(file, std::ios::binary);
	const bool whole = static_cast<bool>(in.read(head.data(), head.size()));
	if (!whatever && whole && Reader(std::as_bytes(std::span(head)).subspan(4)).number(4) == kVersion) {
		return {};
	}
	constexpr int kMostOld = 100;
	for (int i = 1; i <= kMostOld; ++i) {
		auto old = file;
		old += ".old" + std::to_string(i);
		if (std::filesystem::copy_file(file, old, std::filesystem::copy_options::skip_existing, error)) {
			return {};
		}
		if (error) {
			return std::unexpected(old.string() + ": " + error.message());
		}
	}
	return std::unexpected("there are " + std::to_string(kMostOld) + " old ones beside " + file.string());
}

std::expected<void, std::string> writeCampaign(const std::filesystem::path &file, const Campaign &campaign, const std::string &disc) {
	const std::vector<std::byte> bytes = saveCampaign(campaign, disc);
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

namespace {

std::filesystem::path savedOf(std::filesystem::path file) {
	file += ".saved";
	return file;
}

}  // namespace

std::expected<void, std::string> writeSaved(const std::filesystem::path &file, const Campaign &campaign, const std::string &disc) { return writeCampaign(savedOf(file), campaign, disc); }

std::expected<Campaign, std::string> readSaved(const std::filesystem::path &file, const std::string &disc) {
	auto found = readCampaign(savedOf(file), disc);
	if (!found) {
		return std::unexpected(found.error());
	}
	return *found ? std::expected<Campaign, std::string>(std::move(**found)) : std::unexpected("nothing was saved");
}

std::expected<Campaign, std::string> backToSaved(const std::filesystem::path &file, const Campaign &now, const std::string &disc) {
	auto saved = readSaved(file, disc);
	if (!saved || *saved == now) {
		return saved;
	}
	auto done = writeCampaign(file, now, disc);
	if (done) {
		done = setAside(file, true);
	}
	return done ? std::move(saved) : std::unexpected(done.error());
}

std::expected<void, std::string> deleteSaved(const std::filesystem::path &file) {
	if (auto done = setAside(savedOf(file), true); !done) {
		return done;
	}
	std::error_code error;
	std::filesystem::remove(savedOf(file), error);
	return error ? std::expected<void, std::string>(std::unexpected(error.message())) : std::expected<void, std::string>{};
}

namespace {

constexpr std::string_view kResult = "socom-me mission result 5\nequity ", kResultStrikes = "\nstrikes ", kResultInfluence = "\ninfluence ", kResultDrops = "\ndrops ",
						   kResultStatistics = "\nstatistics";

}  // namespace

std::expected<void, std::string> writeResult(const std::filesystem::path &file, const MissionResult &result) {
	std::ofstream out(file, std::ios::binary);
	out << kResult << result.equity << kResultStrikes << int{result.strikes} << kResultInfluence << result.influence << kResultDrops << int{result.drops} << kResultStatistics;
	for (const std::uint16_t count : result.statistics.counts) {
		out << ' ' << count;
	}
	out << ' ' << result.statistics.crosstalk[0] << ' ' << result.statistics.crosstalk[1];
	for (const std::uint8_t grade : result.statistics.grades) {
		out << ' ' << int{grade};
	}
	out << '\n';
	return out.flush() ? std::expected<void, std::string>{} : std::unexpected("cannot write " + file.string());
}

std::optional<MissionResult> readResult(const std::filesystem::path &file) {
	std::ifstream in(file, std::ios::binary);
	std::array<char, 256> bytes{};
	in.read(bytes.data(), bytes.size());
	std::string_view text(bytes.data(), static_cast<std::size_t>(in.gcount()));
	if (!text.starts_with(kResult) || !text.ends_with('\n')) {
		return std::nullopt;
	}
	text = text.substr(kResult.size(), text.size() - kResult.size() - 1);
	MissionResult out;
	const std::size_t at = text.find(kResultStrikes);
	const std::size_t then = text.find(kResultInfluence, at == std::string_view::npos ? 0 : at);
	const std::size_t last = text.find(kResultDrops, then == std::string_view::npos ? 0 : then);
	const std::size_t stats = text.find(kResultStatistics, last == std::string_view::npos ? 0 : last);
	if (at == std::string_view::npos || then == std::string_view::npos || last == std::string_view::npos || stats == std::string_view::npos) {
		return std::nullopt;
	}
	const auto number = [](std::string_view digits, auto &value) {
		const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
		return error == std::errc{} && end == digits.data() + digits.size();
	};
	const bool good = number(text.substr(0, at), out.equity) && number(text.substr(at + kResultStrikes.size(), then - at - kResultStrikes.size()), out.strikes) && number(text.substr(then + kResultInfluence.size(), last - then - kResultInfluence.size()), out.influence) &&
					  number(text.substr(last + kResultDrops.size(), stats - last - kResultDrops.size()), out.drops);
	// Then each number after a space.
	std::string_view rest = text.substr(stats + kResultStatistics.size());
	bool all = true;
	const auto next = [&](auto &value) {
		const std::size_t end = rest.find(' ', 1);
		all = all && rest.starts_with(' ') && number(rest.substr(1, end == std::string_view::npos ? std::string_view::npos : end - 1), value);
		rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end);
	};
	for (std::uint16_t &count : out.statistics.counts) {
		next(count);
	}
	for (std::uint16_t &count : out.statistics.crosstalk) {
		next(count);
	}
	for (std::uint8_t &grade : out.statistics.grades) {
		next(grade);
		all = all && grade <= Statistics::kBest;
	}
	return good && all && rest.empty() && out.equity <= kMostEquity && out.strikes <= Campaign::kMostStrikes && out.drops <= Campaign::kMostDrops && out.influence >= -Campaign::kMostInfluence && out.influence <= Campaign::kMostInfluence ? std::optional(out) : std::nullopt;
}

}  // namespace socom::apps
