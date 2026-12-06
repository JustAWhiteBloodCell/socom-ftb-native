#include "formats/mesh.h"

#include <algorithm>
#include <bit>
#include <string>

#include "formats/bytes.h"
#include "formats/pixels.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x80;
constexpr std::size_t kBlock = 0x140;
constexpr std::size_t kAlign = 64;

// PSP graphics commands, by the top byte of a word.
constexpr unsigned kNop = 0x00, kVertexAddress = 0x01, kPrim = 0x04, kReturn = 0x0B, kBase = 0x10, kVertexType = 0x12;
constexpr unsigned kBlockStart = 0x20;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "mesh: " + what}; }
Error unsupported(const std::string &what) { return Error{ErrorCode::Unsupported, "mesh: " + what}; }

std::size_t alignUp(std::size_t n) { return (n + kAlign - 1) / kAlign * kAlign; }

float readFloat(std::span<const std::byte> bytes, std::size_t at) { return std::bit_cast<float>(le32(bytes, at)); }

std::expected<VertexFormat, Error> decodeFormat(std::uint32_t bits) {
	const auto field = [bits](unsigned shift, unsigned mask) { return (bits >> shift) & mask; };
	// Indices, morph targets, screen-space vertices: nothing on the disc has them.
	if (field(11, 3) != 0 || field(17, 0x7F) != 0) {
		return std::unexpected(unsupported("indexed, morphed or untransformed vertices"));
	}
	if (field(7, 3) != 3) {
		return std::unexpected(unsupported("positions that are not floats"));
	}
	const unsigned color = field(2, 7);
	if (color >= 1 && color <= 3) {
		return std::unexpected(unsupported("color format"));
	}
	constexpr std::size_t kWidth[] = {0, 1, 2, 4};
	std::size_t offset = 0;
	const auto add = [&offset](std::size_t width, std::size_t count) {
		offset = (offset + width - 1) / width * width;
		const std::size_t start = offset;
		offset += width * count;
		return start;
	};
	VertexFormat format{.bits = bits};
	if (const auto width = kWidth[field(9, 3)]; width != 0) {
		format.weights = field(14, 7) + 1;
		add(width, format.weights);
	}
	if (const auto width = kWidth[field(0, 3)]; width != 0) {
		format.uv = add(width, 2);
	}
	if (color != 0) {
		format.color = add(color == 7 ? 4 : 2, 1);
	}
	if (const auto width = kWidth[field(5, 3)]; width != 0) {
		format.normal = add(width, 3);
	}
	format.position = add(4, 3);
	// Float positions make 4 the largest alignment there is.
	format.stride = (offset + 3) / 4 * 4;
	return format;
}

// Reads the list at `at` and moves it past the return. Leaves list.vertices unset.
std::expected<DrawList, Error> readList(std::span<const std::byte> object, std::size_t &at) {
	DrawList list;
	bool haveFormat = false;
	while (true) {
		if (at > object.size() || object.size() - at < 4) {
			return std::unexpected(corrupt("draw list does not end"));
		}
		const std::uint32_t word = le32(object, at);
		at += 4;
		const unsigned command = word >> 24;
		const std::uint32_t argument = word & 0xFFFFFF;
		if (!haveFormat && command != kVertexType) {
			return std::unexpected(corrupt("draw list does not start with a vertex format"));
		}
		switch (command) {
		case kVertexType: {
			if (haveFormat) {
				return std::unexpected(unsupported("two vertex formats in a list"));
			}
			auto format = decodeFormat(argument);
			if (!format) {
				return std::unexpected(format.error());
			}
			list.format = *format;
			haveFormat = true;
			break;
		}
		case kBase:
		case kVertexAddress:
			// The game fills these in when it loads the mesh.
			if (argument != 0) {
				return std::unexpected(unsupported("a stored vertex address"));
			}
			break;
		case kPrim: {
			const unsigned primitive = (argument >> 16) & 7;
			if (primitive > 6) {
				return std::unexpected(unsupported("primitive type"));
			}
			list.draws.push_back({static_cast<std::uint8_t>(primitive), static_cast<std::uint16_t>(argument & 0xFFFF)});
			list.count += argument & 0xFFFF;
			break;
		}
		case kNop:
			break;
		case kReturn:
			return list;
		default:
			return std::unexpected(unsupported("draw command " + std::to_string(command)));
		}
	}
}

Material readMaterial(std::span<const std::byte> block) {
	Material material;
	material.texture = le32(block, 0x74);
	material.culled = (le32(block, 0x0C) & 1) != 0;
	material.writesDepth = (le32(block, 0x14) & 1) == 0;
	material.translucent = (le32(block, 0x118) >> 24 & 1) != 0 || (le32(block, 0x6C) & 0xFF) != 0xFF;
	for (std::size_t corner = 0; corner < 8; ++corner) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			material.middle[axis] += readFloat(block, 0x80 + 12 * corner + 4 * axis) / 8;
		}
	}
	material.fogged = (le32(block, 0x04) & 1) != 0;
	material.uvScale = {readFloat(block, 0x100), readFloat(block, 0x104)};
	material.uvOffset = {readFloat(block, 0x108), readFloat(block, 0x10C)};
	const std::uint32_t color = le32(block, 0xFC);
	for (unsigned i = 0; i < 4; ++i) {
		constexpr unsigned kShift[] = {16, 8, 0, 24};
		material.color[i] = static_cast<std::uint8_t>(color >> kShift[i]);
	}
	return material;
}

// The box of the whole mesh, eight corners at 0C: the same in every layout.
void readBox(std::span<const std::byte> object, Mesh &mesh) {
	mesh.hash = le32(object, 0x08);
	for (std::size_t corner = 0; corner < mesh.box.size(); ++corner) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			mesh.box[corner][axis] = readFloat(object, 0x0C + 12 * corner + 4 * axis);
		}
	}
}

// Where a block of 0x180 keeps what a material is made of; docs/re/ftb1.md, by the values that FTB2's have at theirs.
struct Fields180 {
	static constexpr std::size_t kFog = 0x00, kCull = 0x18, kDepthMask = 0x20, kAlpha = 0x08, kTexture = 0xB0, kCorners = 0xC0, kColor = 0x150, kUvScale = 0x138,
								 kUvOffset = 0x140, kDraw = 0x128, kFormat = 0x12C;
};

Material readMaterial180(std::span<const std::byte> block) {
	using F = Fields180;
	Material material;
	material.texture = le32(block, F::kTexture);
	material.culled = (le32(block, F::kCull) & 1) != 0;
	material.writesDepth = (le32(block, F::kDepthMask) & 1) == 0;
	// FTB2's flag of being translucent (its word 118) has no place found in these blocks; the alpha of the state is used alone.
	material.translucent = (le32(block, F::kAlpha) & 0xFF) != 0xFF;
	for (std::size_t corner = 0; corner < 8; ++corner) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			material.middle[axis] += readFloat(block, F::kCorners + 12 * corner + 4 * axis) / 8;
		}
	}
	material.fogged = (le32(block, F::kFog) & 1) != 0;
	material.uvScale = {readFloat(block, F::kUvScale), readFloat(block, F::kUvScale + 4)};
	material.uvOffset = {readFloat(block, F::kUvOffset), readFloat(block, F::kUvOffset + 4)};
	const std::uint32_t color = le32(block, F::kColor);
	for (unsigned i = 0; i < 4; ++i) {
		constexpr unsigned kShift[] = {16, 8, 0, 24};
		material.color[i] = static_cast<std::uint8_t>(color >> kShift[i]);
	}
	return material;
}

Error notOf180(const std::string &what) { return Error{ErrorCode::Unsupported, "mesh-180: " + what}; }
Error corrupt180(const std::string &what) { return Error{ErrorCode::Corrupt, "mesh-180: " + what}; }

}  // namespace

std::expected<Mesh, Error> parseMesh180(std::span<const std::byte> object) {
	constexpr std::size_t kBlock180 = 0x180, kBonesAlign = 16;
	constexpr std::uint32_t kWeighted = 4;  // of the flags in word 78's high half
	if (object.size() < kHeader) {
		return std::unexpected(corrupt180("shorter than its header"));
	}
	if (le32(object, 0x74) != kHeader) {
		return std::unexpected(notOf180("not the mesh-180 layout"));
	}
	const std::uint32_t blocksWord = le32(object, 0x78);
	const std::size_t blocks = blocksWord & 0xFFFF;
	const std::size_t vertices = le32(object, 0x70);
	if (blocks == 0 || blocks > (object.size() - kHeader) / kBlock180 || vertices < kHeader + kBlock180 * blocks || vertices > object.size()) {
		return std::unexpected(corrupt180("state block count, or where the vertices start"));
	}
	Mesh mesh;
	readBox(object, mesh);
	mesh.firstGroup = blocks;
	std::size_t weights = 0;
	for (std::size_t i = 0; i < blocks; ++i) {
		const auto block = object.subspan(kHeader + kBlock180 * i, kBlock180);
		mesh.materials.push_back(readMaterial180(block));
		auto format = decodeFormat(le32(block, Fields180::kFormat));
		if (!format) {
			// Named by this layout, as every error of it is.
			return std::unexpected(Error{format.error().code, "mesh-180: " + format.error().message.substr(std::string_view("mesh: ").size())});
		}
		const std::uint32_t draw = le32(block, Fields180::kDraw);
		const unsigned primitive = (draw >> 16) & 0xFF;
		if (primitive > 6) {
			return std::unexpected(notOf180("primitive type"));
		}
		if ((draw >> 24) != format->stride) {
			return std::unexpected(corrupt180("a draw's vertex size is not its format's"));
		}
		DrawList list{.format = *format, .vertices = 0, .count = draw & 0xFFFF, .draws = {{static_cast<std::uint8_t>(primitive), static_cast<std::uint16_t>(draw & 0xFFFF)}}, .bones = {}};
		weights += list.format.weights;
		mesh.lists.push_back(std::move(list));
	}
	const bool weighted = weights != 0;
	if (weighted != ((blocksWord >> 16 & kWeighted) != 0)) {
		return std::unexpected(corrupt180("the flag of weights is not what the blocks have"));
	}
	// A byte for each weight of each block, after the blocks, then the vertices.
	std::size_t bones = kHeader + kBlock180 * blocks;
	if (vertices - bones != (weights + kBonesAlign - 1) / kBonesAlign * kBonesAlign) {
		return std::unexpected(corrupt180("the bones do not fill what is between the blocks and the vertices"));
	}
	std::size_t at = vertices;
	for (DrawList &list : mesh.lists) {
		for (const std::byte bone : object.subspan(bones, list.format.weights)) {
			list.bones.push_back(std::to_integer<std::uint8_t>(bone));
		}
		bones += list.format.weights;
		list.vertices = at;
		const std::size_t bytes = list.format.stride * list.count;
		if (bytes > object.size() - at) {
			return std::unexpected(corrupt180("vertices outside the object"));
		}
		at += bytes;
	}
	return mesh;
}

std::expected<Mesh, Error> parseMesh(std::span<const std::byte> object) {
	if (object.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	// Fireteam Bravo 1's layout differs here: parseMesh180.
	if (le32(object, 0x6C) != kHeader || le32(object, 0x78) != 0xFFFFFFFF) {
		return std::unexpected(unsupported("not the known layout"));
	}
	Mesh mesh;
	readBox(object, mesh);
	const std::uint32_t counts = le32(object, 0x70);
	mesh.firstGroup = counts & 0xFFFF;
	const std::size_t secondGroup = counts >> 16;
	const std::size_t blocks = mesh.firstGroup + secondGroup;
	if (blocks == 0 || blocks > (object.size() - kHeader) / kBlock) {
		return std::unexpected(corrupt("state block count"));
	}
	if (le32(object, 0x74) != (secondGroup == 0 ? 0 : kHeader + kBlock * mesh.firstGroup)) {
		return std::unexpected(corrupt("second group"));
	}
	for (std::size_t i = 0; i < blocks; ++i) {
		if (le32(object, kHeader + kBlock * i) >> 24 != kBlockStart) {
			return std::unexpected(corrupt("state block"));
		}
		mesh.materials.push_back(readMaterial(object.subspan(kHeader + kBlock * i, kBlock)));
		mesh.materials.back().secondGroup = i >= mesh.firstGroup;
	}

	std::size_t at = kHeader + kBlock * blocks;
	mesh.lists.reserve(blocks);
	for (std::size_t i = 0; i < blocks; ++i) {
		at = alignUp(at);
		auto list = readList(object, at);
		if (!list) {
			return std::unexpected(list.error());
		}
		mesh.lists.push_back(std::move(*list));
	}
	// The bones of all lists, then their vertices, each packed in list order.
	std::size_t bones = alignUp(at);
	for (DrawList &list : mesh.lists) {
		if (bones > object.size() || list.format.weights > object.size() - bones) {
			return std::unexpected(corrupt("bones outside the object"));
		}
		for (const std::byte bone : object.subspan(bones, list.format.weights)) {
			list.bones.push_back(std::to_integer<std::uint8_t>(bone));
		}
		bones += list.format.weights;
	}
	std::size_t vertices = (bones + 3) / 4 * 4;
	for (DrawList &list : mesh.lists) {
		list.vertices = vertices;
		const std::size_t bytes = list.format.stride * list.count;
		if (vertices > object.size() || bytes > object.size() - vertices) {
			return std::unexpected(corrupt("vertices outside the object"));
		}
		vertices += bytes;
	}
	return mesh;
}

void applyScrolls(Mesh &mesh, std::span<const Scroll> scrolls) {
	for (const Scroll &scroll : scrolls) {
		if (scroll.mesh == mesh.hash && scroll.block < mesh.materials.size()) {
			mesh.materials[scroll.block].scroll = scroll.speed;
		}
	}
}

std::array<float, 3> position(std::span<const std::byte> object, const DrawList &list, std::size_t index) {
	const std::size_t at = list.vertices + list.format.stride * index + list.format.position;
	return {readFloat(object, at), readFloat(object, at + 4), readFloat(object, at + 8)};
}

MeshVertex vertex(std::span<const std::byte> object, const DrawList &list, std::size_t index) {
	const VertexFormat &format = list.format;
	const std::size_t at = list.vertices + format.stride * index;
	MeshVertex out{.weights = {}, .position = position(object, list, index), .uv = {}, .color = std::nullopt, .normal = std::nullopt};
	// Only 8-bit weights are on the disc.
	for (std::size_t i = 0; i < format.weights && (format.bits >> 9 & 3) == 1; ++i) {
		out.weights[i] = static_cast<float>(std::to_integer<std::uint32_t>(object[at + i])) / 128;
	}
	for (std::size_t axis = 0; axis < 2; ++axis) {
		const std::size_t uv = at + format.uv;
		const auto byteAt = [&](std::size_t i) { return std::to_integer<std::uint32_t>(object[uv + i]); };
		switch (format.bits & 3) {
		case 1: out.uv[axis] = static_cast<float>(byteAt(axis)) / 128; break;
		case 2: out.uv[axis] = static_cast<float>(byteAt(2 * axis) | byteAt(2 * axis + 1) << 8) / 32768; break;
		case 3: out.uv[axis] = readFloat(object, uv + 4 * axis); break;
		default: break;
		}
	}
	// Only 8-bit normals are on the disc. Others are skipped, but not read.
	if ((format.bits >> 5 & 3) == 1) {
		out.normal.emplace();
		for (std::size_t axis = 0; axis < 3; ++axis) {
			(*out.normal)[axis] = std::bit_cast<std::int8_t>(object[at + format.normal + axis]);
		}
	}
	if (const unsigned color = format.bits >> 2 & 7; color != 0) {
		out.color = unpackColor(object, at + format.color, static_cast<PaletteFormat>(color - 4));
	}
	return out;
}

}  // namespace socom::formats
