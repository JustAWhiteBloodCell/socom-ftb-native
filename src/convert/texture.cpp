#include "convert/texture.h"

#include "cache/sha256.h"
#include "formats/bytes.h"
#include "formats/pixels.h"

namespace socom::convert {

namespace {

using cache::Bytes;

// Cached form: width, height, pixels.
Bytes encode(const formats::Texture &texture, std::span<const std::uint8_t> rgba) {
	Bytes out;
	out.reserve(8 + rgba.size());
	for (const std::uint32_t value : {texture.width, texture.height}) {
		for (int shift = 0; shift < 32; shift += 8) {
			out.push_back(static_cast<std::byte>(value >> shift));
		}
	}
	const auto pixels = std::as_bytes(rgba);
	out.insert(out.end(), pixels.begin(), pixels.end());
	return out;
}

std::optional<Picture> decode(std::span<const std::byte> bytes) {
	if (bytes.size() < 8) {
		return std::nullopt;
	}
	Picture picture{formats::le32(bytes, 0), formats::le32(bytes, 4), {}};
	const auto pixels = bytes.subspan(8);
	if (std::uint64_t{picture.width} * picture.height * 4 != pixels.size()) {
		return std::nullopt;
	}
	const auto *first = reinterpret_cast<const std::uint8_t *>(pixels.data());
	picture.rgba.assign(first, first + pixels.size());
	return picture;
}

}  // namespace

std::expected<Picture, Error> convertTexture(cache::Store &store, std::span<const std::byte> record) {
	const std::string source = cache::toHex(cache::sha256(record));
	const auto build = [&]() -> std::expected<Bytes, Error> {
		const auto texture = formats::parseTexture(record);
		if (!texture) {
			return std::unexpected(texture.error());
		}
		const auto rgba = formats::decodePixels(*texture, record);
		if (!rgba) {
			return std::unexpected(rgba.error());
		}
		return encode(*texture, *rgba);
	};
	const auto bytes = store.getOrBuild<Error>({source, kTextureConverter, ""}, build);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	auto picture = decode(*bytes);
	if (!picture) {
		return std::unexpected(Error{disc::ErrorCode::Corrupt, "cached texture has the wrong shape"});
	}
	return std::move(*picture);
}

}  // namespace socom::convert
