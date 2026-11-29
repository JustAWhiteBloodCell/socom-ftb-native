#include "disc/cso.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <optional>
#include <vector>

namespace socom::disc {

namespace {

constexpr std::uint64_t kHeaderSize = 24;
constexpr std::uint32_t kPlainFlag = 0x80000000u;
// Far beyond what encoders write. They keep sizes computed from the header small.
constexpr std::uint32_t kMaxBlockSize = 1u << 20;
constexpr unsigned kMaxAlignShift = 16;

std::uint64_t readLe(std::span<const std::byte> bytes) {
	std::uint64_t value = 0;
	for (std::size_t i = 0; i < bytes.size(); ++i) {
		value |= std::to_integer<std::uint64_t>(bytes[i]) << (8 * i);
	}
	return value;
}

Error corrupt(const char *what) { return Error{ErrorCode::Corrupt, std::string("CSO: ") + what}; }

// Raw deflate that must produce exactly out.size() bytes.
bool inflateExact(std::span<std::byte> in, std::span<std::byte> out) {
	z_stream stream{};
	if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
		return false;
	}
	stream.next_in = reinterpret_cast<Bytef *>(in.data());
	stream.avail_in = static_cast<uInt>(in.size());
	stream.next_out = reinterpret_cast<Bytef *>(out.data());
	stream.avail_out = static_cast<uInt>(out.size());
	const int result = inflate(&stream, Z_FINISH);
	const bool complete = result == Z_STREAM_END && stream.avail_out == 0;
	inflateEnd(&stream);
	return complete;
}

class CsoDisc final : public Disc {
public:
	CsoDisc(File file, std::uint64_t size, std::uint32_t blockSize, unsigned alignShift,
			std::vector<std::uint32_t> index)
		: file_(std::move(file)), size_(size), blockSize_(blockSize), alignShift_(alignShift),
		  index_(std::move(index)), block_(blockSize) {}

	std::uint64_t size() const override { return size_; }

private:
	std::uint64_t position(std::uint64_t entry) const {
		return static_cast<std::uint64_t>(index_[entry] & ~kPlainFlag) << alignShift_;
	}

	std::expected<void, Error> readInRange(std::uint64_t offset, std::span<std::byte> out) override {
		while (!out.empty()) {
			const std::uint64_t block = offset / blockSize_;
			const auto within = static_cast<std::size_t>(offset % blockSize_);
			if (auto loaded = loadBlock(block); !loaded) {
				return loaded;
			}
			const std::size_t count = std::min(out.size(), blockSize_ - within);
			std::memcpy(out.data(), block_.data() + within, count);
			out = out.subspan(count);
			offset += count;
		}
		return {};
	}

	std::expected<void, Error> loadBlock(std::uint64_t block) {
		if (loaded_ == block) {
			return {};
		}
		loaded_.reset();
		// openCso checked that positions ascend and stay inside the file.
		const std::uint64_t begin = position(block);
		const std::uint64_t stored = position(block + 1) - begin;
		const auto length = static_cast<std::size_t>(std::min<std::uint64_t>(blockSize_, size_ - block * blockSize_));
		const std::span<std::byte> target(block_.data(), length);
		if ((index_[block] & kPlainFlag) != 0) {
			// Alignment padding can make a plain block longer than its data, never shorter.
			if (stored < length) {
				return std::unexpected(corrupt("plain block is too short"));
			}
			if (auto done = file_.read(begin, target); !done) {
				return done;
			}
		} else {
			if (stored > 2ull * blockSize_ + (1ull << alignShift_)) {
				return std::unexpected(corrupt("compressed block is too long"));
			}
			packed_.resize(static_cast<std::size_t>(stored));
			if (auto done = file_.read(begin, packed_); !done) {
				return done;
			}
			if (!inflateExact(packed_, target)) {
				return std::unexpected(corrupt("block does not decompress"));
			}
		}
		loaded_ = block;
		return {};
	}

	File file_;
	std::uint64_t size_;
	std::uint32_t blockSize_;
	unsigned alignShift_;
	std::vector<std::uint32_t> index_;
	std::vector<std::byte> block_;
	std::vector<std::byte> packed_;
	std::optional<std::uint64_t> loaded_;
};

}  // namespace

std::expected<std::unique_ptr<Disc>, Error> openCso(File file) {
	std::array<std::byte, kHeaderSize> header;
	if (auto done = file.read(0, header); !done) {
		return std::unexpected(done.error());
	}
	const std::span<const std::byte> h(header);
	const std::uint64_t headerSize = readLe(h.subspan(4, 4));
	const std::uint64_t size = readLe(h.subspan(8, 8));
	const auto blockSize = static_cast<std::uint32_t>(readLe(h.subspan(16, 4)));
	const auto version = std::to_integer<unsigned>(h[20]);
	const auto alignShift = std::to_integer<unsigned>(h[21]);

	if (version > 1) {
		return std::unexpected(Error{ErrorCode::Unsupported, "CSO: version " + std::to_string(version)});
	}
	// Common encoders leave the header size 0, so it can only be checked when it is set.
	if (headerSize != 0 && headerSize != kHeaderSize) {
		return std::unexpected(corrupt("header size"));
	}
	if (!std::has_single_bit(blockSize) || blockSize < kSectorSize || blockSize > kMaxBlockSize) {
		return std::unexpected(corrupt("block size"));
	}
	if (alignShift > kMaxAlignShift) {
		return std::unexpected(corrupt("alignment"));
	}
	if (size == 0 || size % kSectorSize != 0) {
		return std::unexpected(corrupt("disc size"));
	}

	// Compared by division and against the file itself, so a huge size cannot overflow or allocate.
	const std::uint64_t blocks = size / blockSize + (size % blockSize != 0 ? 1 : 0);
	if (blocks >= (file.size() - kHeaderSize) / 4) {
		return std::unexpected(corrupt("index does not fit in the file"));
	}
	std::vector<std::byte> raw(static_cast<std::size_t>((blocks + 1) * 4));
	if (auto done = file.read(kHeaderSize, raw); !done) {
		return std::unexpected(done.error());
	}
	std::vector<std::uint32_t> index(static_cast<std::size_t>(blocks + 1));
	std::uint64_t previous = kHeaderSize + raw.size();
	for (std::size_t i = 0; i < index.size(); ++i) {
		index[i] = static_cast<std::uint32_t>(readLe(std::span<const std::byte>(raw).subspan(i * 4, 4)));
		const std::uint64_t at = static_cast<std::uint64_t>(index[i] & ~kPlainFlag) << alignShift;
		if (at < previous || at > file.size()) {
			return std::unexpected(corrupt("index entry out of order or out of range"));
		}
		previous = at;
	}
	return std::make_unique<CsoDisc>(std::move(file), size, blockSize, alignShift, std::move(index));
}

}  // namespace socom::disc
