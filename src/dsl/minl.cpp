#include "dsl/minl.h"

namespace socom::dsl {

namespace {

// A head of 20 bytes with a vector at 10 of the records; a record has where its intel is at 24, how many items of 10 bytes at
// 2C, and where its mission is at 30. Intel and missions follow the records in their order.
constexpr std::size_t kHead = 0x20, kVector = 0x10, kRecord = 0x38, kIntelAt = 0x24, kIntelCount = 0x2C, kMissionAt = 0x30, kItem = 0x10;
constexpr std::size_t kMostRecords = 4096, kMostItems = 256;

std::optional<std::uint32_t> word(std::span<const std::byte> bytes, std::size_t at) {
	if (at > bytes.size() || bytes.size() - at < 4) {
		return std::nullopt;
	}
	return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
		   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

void add(std::vector<std::byte> &out, std::uint32_t value) {
	for (int i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

void put(std::vector<std::byte> &out, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		out[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// Where an MSNd that begins there ends: its last section's start and size.
std::optional<std::size_t> missionEnd(std::span<const std::byte> bytes, std::size_t at) {
	const auto begin = word(bytes, at + 0x1C + 16 * 6), size = word(bytes, at + 0x1C + 16 * 6 + 12);
	if (!begin || !size || *begin < at || *begin > bytes.size() || *size > bytes.size() - *begin) {
		return std::nullopt;
	}
	return *begin + *size;
}

}  // namespace

std::expected<Minl, std::string> readMinl(std::span<const std::byte> entry) {
	if (entry.size() < kHead) {
		return std::unexpected("shorter than its head");
	}
	Minl out;
	for (std::size_t at = 0; at < kHead; at += 4) {
		out.head.push_back(*word(entry, at));
	}
	const std::uint32_t begin = out.head[kVector / 4], end = out.head[kVector / 4 + 1];
	if (begin != kHead || end < begin || (end - begin) % kRecord != 0 || (end - begin) / kRecord > kMostRecords || end > entry.size() || out.head[kVector / 4 + 2] != end ||
		out.head[kVector / 4 + 3] != entry.size() - begin) {
		return std::unexpected("its vector of records");
	}
	std::fill_n(out.head.begin() + kVector / 4, 4, 0u);
	std::size_t at = end;
	for (std::size_t place = begin; place < end; place += kRecord) {
		MinlRecord record;
		for (std::size_t i = 0; i < kRecord; i += 4) {
			record.words.push_back(*word(entry, place + i));
		}
		const std::uint32_t intel = record.words[kIntelAt / 4], count = record.words[kIntelCount / 4], mission = record.words[kMissionAt / 4];
		if (count > kMostItems || (count > 0 && intel != at)) {
			return std::unexpected("intel out of its place");
		}
		for (std::size_t i = 0; i < count * kItem; i += 4) {
			const auto one = word(entry, at + i);
			if (!one) {
				return std::unexpected("intel outside");
			}
			record.intel.push_back(*one);
		}
		at += count * kItem;
		if (mission != 0) {
			const auto missionStop = mission == at ? missionEnd(entry, at) : std::nullopt;
			if (!missionStop) {
				return std::unexpected("a mission out of its place");
			}
			auto msnd = readMsnd(entry.subspan(at, *missionStop - at), static_cast<std::uint32_t>(at));
			if (!msnd) {
				return std::unexpected("a mission: " + msnd.error());
			}
			record.mission = std::move(*msnd);
			at = *missionStop;
		}
		record.words[kIntelAt / 4] = record.words[kIntelCount / 4] = record.words[kMissionAt / 4] = 0;
		out.records.push_back(std::move(record));
	}
	if (at != entry.size()) {
		return std::unexpected("what follows its missions");
	}
	return out;
}

std::vector<std::byte> writeMinl(const Minl &minl) {
	std::vector<std::byte> out;
	for (std::size_t i = 0; i < kHead / 4; ++i) {
		add(out, i < minl.head.size() ? minl.head[i] : 0);
	}
	const std::size_t begin = out.size();
	for (const MinlRecord &record : minl.records) {
		for (std::size_t i = 0; i < kRecord / 4; ++i) {
			add(out, i < record.words.size() ? record.words[i] : 0);
		}
	}
	const std::size_t end = out.size();
	for (std::size_t i = 0; i < minl.records.size(); ++i) {
		const MinlRecord &record = minl.records[i];
		const std::size_t place = begin + i * kRecord;
		if (!record.intel.empty()) {
			put(out, place + kIntelAt, static_cast<std::uint32_t>(out.size()));
			put(out, place + kIntelCount, static_cast<std::uint32_t>(record.intel.size() * 4 / kItem));
			for (const std::uint32_t one : record.intel) {
				add(out, one);
			}
		}
		if (record.mission) {
			put(out, place + kMissionAt, static_cast<std::uint32_t>(out.size()));
			const auto bytes = writeMsnd(*record.mission, static_cast<std::uint32_t>(out.size()));
			out.insert(out.end(), bytes.begin(), bytes.end());
		}
	}
	put(out, kVector, static_cast<std::uint32_t>(begin));
	put(out, kVector + 4, static_cast<std::uint32_t>(end));
	put(out, kVector + 8, static_cast<std::uint32_t>(end));
	put(out, kVector + 12, static_cast<std::uint32_t>(out.size() - begin));
	return out;
}

}  // namespace socom::dsl
