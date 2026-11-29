#include "disc/disc.h"

#include <array>
#include <cstring>

#include "disc/cso.h"
#include "disc/file.h"

namespace socom::disc {

namespace {

class IsoDisc final : public Disc {
public:
	explicit IsoDisc(File file) : file_(std::move(file)) {}

	std::uint64_t size() const override { return file_.size(); }

private:
	std::expected<void, Error> readInRange(std::uint64_t offset, std::span<std::byte> out) override {
		return file_.read(offset, out);
	}

	File file_;
};

}  // namespace

std::expected<void, Error> Disc::read(std::uint64_t offset, std::span<std::byte> out) {
	if (offset > size() || out.size() > size() - offset) {
		return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end of the disc"});
	}
	return readInRange(offset, out);
}

std::expected<std::unique_ptr<Disc>, Error> openDisc(const std::filesystem::path &path) {
	auto file = File::open(path);
	if (!file) {
		return std::unexpected(file.error());
	}
	std::array<char, 4> magic{};
	if (file->size() >= magic.size()) {
		if (auto done = file->read(0, std::as_writable_bytes(std::span(magic))); !done) {
			return std::unexpected(done.error());
		}
	}
	if (std::memcmp(magic.data(), "CISO", magic.size()) == 0) {
		return openCso(std::move(*file));
	}
	for (const char *other : {"ZISO", "JISO", "DAX\0", "MCom"}) {
		if (std::memcmp(magic.data(), other, magic.size()) == 0) {
			return std::unexpected(Error{ErrorCode::Unsupported, "only ISO and CSO images are supported"});
		}
	}
	if (file->size() == 0 || file->size() % kSectorSize != 0) {
		return std::unexpected(Error{ErrorCode::Corrupt, "ISO: not a whole number of sectors"});
	}
	return std::make_unique<IsoDisc>(std::move(*file));
}

}  // namespace socom::disc
