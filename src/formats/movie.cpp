#include "formats/movie.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kLibraryHead = 40;
constexpr std::size_t kMovieHead = 32;
constexpr std::size_t kMovieWords = 27;
constexpr std::uint16_t kNone = 0xFFFF;
constexpr std::uint32_t kNoTexture = 0xFFFFFFFF;
constexpr std::uint32_t kTriangles = 3, kRectangles = 6;
constexpr std::uint32_t kPlain = 0x180, kTextured = 0x182;
constexpr std::uint32_t kMeshVersion = 3;
constexpr std::uint16_t kWraps = 0x1800;

// What the reading functions below throw among themselves. Nothing leaves this file.
struct Failure {
	Error error;
};

[[noreturn]] void corrupt(const std::string &what) { throw Failure{Error{ErrorCode::Corrupt, "movies: " + what}}; }
[[noreturn]] void unsupported(const std::string &what) { throw Failure{Error{ErrorCode::Unsupported, "movies: " + what}}; }

class Reader {
public:
	// The range has to be inside bytes.
	Reader(std::span<const std::byte> bytes, std::size_t begin, std::size_t end) : bytes_(bytes), begin_(begin), at_(begin), end_(end) {}

	std::uint32_t u32() {
		need(1, 4);
		at_ += 4;
		return le32(bytes_, at_ - 4);
	}
	std::uint16_t u16() {
		need(1, 2);
		const auto low = std::to_integer<unsigned>(bytes_[at_]), high = std::to_integer<unsigned>(bytes_[at_ + 1]);
		at_ += 2;
		return static_cast<std::uint16_t>(low | high << 8);
	}
	std::int16_t s16() { return static_cast<std::int16_t>(u16()); }
	// So that a count cannot ask for more memory than its items have bytes.
	std::size_t count(std::size_t items, std::size_t size) const {
		need(items, size);
		return items;
	}
	// And goes on at a multiple of 4 from where this reader started.
	std::span<const std::byte> bytes(std::size_t size) {
		need(size, 1);
		const auto out = bytes_.subspan(at_, size);
		at_ += size;
		align();
		return out;
	}
	void align() { at_ = std::min(end_, begin_ + (at_ - begin_ + 3) / 4 * 4); }
	std::size_t left() const { return end_ - at_; }

private:
	void need(std::size_t items, std::size_t size) const {
		if (items > (end_ - at_) / size) {
			corrupt("cut short");
		}
	}

	std::span<const std::byte> bytes_;
	std::size_t begin_;
	std::size_t at_;
	std::size_t end_;
};

// Alpha, red, green, blue from the top byte.
Color color(std::uint32_t value) {
	return {static_cast<std::uint8_t>(value >> 16), static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value),
			static_cast<std::uint8_t>(value >> 24)};
}

std::vector<std::byte> copy(std::span<const std::byte> bytes) { return {bytes.begin(), bytes.end()}; }

struct MeshSurface {
	std::uint32_t primitive = 0;
	Surface surface;
};

// Meshes start at begin, and their offsets count from there.
std::vector<std::vector<MeshSurface>> readMeshes(std::span<const std::byte> entry, std::size_t begin, std::size_t end, std::size_t textures) {
	const auto at = [&](std::size_t offset) {
		if (offset > end - begin) {
			corrupt("mesh data outside");
		}
		return Reader(entry, begin + offset, end);
	};
	Reader head = at(0);
	if (head.u32() != kMeshVersion) {
		unsupported("mesh version");
	}
	const std::size_t number = head.u32();
	Reader list = at(head.u32());
	std::vector<std::vector<MeshSurface>> meshes(list.count(number, 4));
	// Nothing on the disc is used twice, so data cannot be multiplied by naming it often.
	std::size_t budget = end - begin;
	const auto spend = [&](std::size_t size) {
		if (size > budget) {
			corrupt("mesh data used twice");
		}
		budget -= size;
	};
	for (auto &mesh : meshes) {
		Reader object = at(list.u32());
		object.u32();
		const std::size_t surfaces = object.u32();
		Reader offsets = at(object.u32());
		offsets.count(surfaces, 4);
		spend(16 + surfaces * 4);
		mesh.reserve(surfaces);
		for (std::size_t i = 0; i < surfaces; ++i) {
			Reader record = at(offsets.u32());
			MeshSurface out;
			out.primitive = record.u32();
			const std::uint32_t type = record.u32(), first = record.u32(), vertices = record.u32(), texture = record.u32();
			out.surface.color = color(record.u32());
			if (type != kPlain && type != kTextured) {
				unsupported("vertex type");
			}
			if (texture != kNoTexture) {
				if (texture >= textures) {
					corrupt("texture of a surface");
				}
				out.surface.texture = texture;
			}
			if ((type == kTextured) != out.surface.texture.has_value()) {
				unsupported("surface with only texture or coordinates");
			}
			const std::size_t stride = type == kPlain ? 12 : 16;
			Reader data = at(first);
			data.count(vertices, stride);
			spend(24 + vertices * stride);
			out.surface.vertices.resize(vertices);
			for (SurfaceVertex &vertex : out.surface.vertices) {
				if (type == kTextured) {
					vertex.u = static_cast<float>(data.u16()) / 32768.0f;
					vertex.v = static_cast<float>(data.u16()) / 32768.0f;
				}
				vertex.x = std::bit_cast<float>(data.u32());
				vertex.y = std::bit_cast<float>(data.u32());
				const float z = std::bit_cast<float>(data.u32());
				if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y) || z != 0) {
					corrupt("vertex");
				}
			}
			mesh.push_back(std::move(out));
		}
	}
	return meshes;
}

class MovieReader {
public:
	MovieReader(std::span<const std::byte> entry, std::size_t at, std::size_t textures, std::size_t fonts)
		: entry_(entry), at_(at), textures_(textures), fonts_(fonts) {}

	Movie read() {
		Reader head(entry_, at_, entry_.size());
		movie_.hash = head.u32();
		const std::size_t size = head.u32();
		head.u32();
		head.u32();
		const std::size_t first = head.u32();
		const std::size_t body = at_ + kMovieHead;
		if (body > entry_.size() || size > entry_.size() - body || first > size) {
			corrupt("movie size");
		}
		Reader r(entry_, body, body + first);
		const auto meshes = readMeshes(entry_, body + first, body + size, textures_);
		readFirst(r, meshes);
		check();
		return std::move(movie_);
	}

private:
	void readFirst(Reader &r, const std::vector<std::vector<MeshSurface>> &meshes) {
		std::array<std::uint32_t, kMovieWords> h{};
		for (auto &word : h) {
			word = r.u32();
		}
		if ((h[0] & 0xFFFF) != 4) {
			unsupported("version");
		}
		movie_.rate = static_cast<double>(h[0] >> 16) / 256;
		movie_.width = h[1] & 0xFFFF;
		movie_.height = h[1] >> 16;
		if (h[8] != 0) {
			unsupported("things of kind 4");
		}
		movie_.dictionary.resize(r.count(h[2], 4));
		for (Thing &thing : movie_.dictionary) {
			const std::uint16_t kind = r.u16();
			thing = {static_cast<ThingKind>(kind), r.u16()};
			if (kind != 0 && kind != 1 && kind != 3 && kind != 5 && kind != 6 && kind != 7) {
				unsupported("kind of thing");
			}
		}
		readShapes(r, h[4], meshes);
		fontNames_ = r.count(h[6], 40);
		r.bytes(fontNames_ * 40);  // names only
		movie_.texts.resize(r.count(h[10], 36));
		for (TextField &text : movie_.texts) {
			text = readText(r);
		}
		readButtons(r, h[12]);
		std::vector<Head> heads(r.count(h[14], 24));
		for (Head &one : heads) {
			one = readHead(r);
		}
		movie_.clips.reserve(heads.size());
		for (const Head &one : heads) {
			movie_.clips.push_back(readTimeline(r, one));
		}
		movie_.main = readTimeline(r, readHead(r));
		movie_.matrices.resize(r.count(h[17] & 0xFFFF, 20));
		for (MovieMatrix &m : movie_.matrices) {
			for (double *value : {&m.a, &m.b, &m.c, &m.d}) {
				*value = static_cast<double>(static_cast<std::int32_t>(r.u32())) / 65536;
			}
			m.x = r.s16();
			m.y = r.s16();
		}
		movie_.colors.resize(r.count(h[19] & 0xFFFF, 8));
		for (auto &one : movie_.colors) {
			for (auto &value : one) {
				value = r.s16();
			}
		}
		const auto strings = r.bytes(h[21] & 0xFFFF);
		movie_.strings.reserve(strings.size());
		for (const std::byte b : strings) {
			movie_.strings.push_back(static_cast<char>(b));
		}
		movie_.hashes.resize(r.count(h[26] & 0xFFFF, 4));
		for (auto &hash : movie_.hashes) {
			hash = r.u32();
		}
		if (r.left() >= 16) {
			corrupt("more than is accounted for");
		}
	}

	void readShapes(Reader &r, std::size_t number, const std::vector<std::vector<MeshSurface>> &meshes) {
		// Mesh 0 is the stage.
		if (meshes.size() != r.count(number, 8) + 1) {
			corrupt("number of meshes");
		}
		std::vector<std::uint16_t> layers(number);
		for (std::size_t i = 0; i < number; ++i) {
			if (r.u16() != i + 1) {
				corrupt("mesh of a shape");
			}
			layers[i] = r.u16();
			r.u32();
		}
		for (const std::uint16_t count : layers) {
			r.bytes(r.count(count, 8) * 8);  // their colors are in the meshes too
		}
		movie_.shapes.resize(number);
		for (std::size_t i = 0; i < number; ++i) {
			for (const MeshSurface &one : meshes[i + 1]) {
				if (one.primitive != kTriangles || one.surface.vertices.size() % 3 != 0) {
					unsupported("shape that is not of triangles");
				}
				movie_.shapes[i].push_back(one.surface);
			}
		}
	}

	TextField readText(Reader &r) {
		std::array<std::uint16_t, 18> w{};
		for (auto &word : w) {
			word = r.u16();
		}
		TextField text;
		if (w[0] != kNone) {
			text.variable = w[0];
		}
		if (w[2] == 0 && w[3] != 0) {
			text.firstText = w[3];
		} else if (w[2] != kNone) {
			text.firstString = w[2];
		}
		text.font = w[4];
		text.size = w[5];
		text.color = color(w[6] | static_cast<std::uint32_t>(w[7]) << 16);
		for (std::size_t i = 0; i < 4; ++i) {
			text.box[i] = static_cast<std::int16_t>(w[13 + i]);
		}
		if ((w[17] & 3) == 3) {
			unsupported("text alignment");
		}
		text.align = static_cast<Align>(w[17] & 3);
		text.wraps = (w[17] & kWraps) == kWraps;
		return text;
	}

	struct Head {
		std::uint16_t frames = 0, layers = 0, coded = 0;
		std::array<std::int16_t, 4> box{};
	};

	static Head readHead(Reader &r) {
		Head head;
		head.frames = r.u16();
		head.layers = r.u16();
		head.coded = r.u16();
		for (auto &value : head.box) {
			value = r.s16();
		}
		r.u16();
		r.u32();
		r.u32();
		return head;
	}

	static Timeline readTimeline(Reader &r, const Head &head) {
		Timeline out{head.frames, head.box, {}, {}};
		out.layers.resize(r.count(head.layers, 8));
		std::vector<std::uint16_t> counts(head.layers);
		for (std::size_t i = 0; i < out.layers.size(); ++i) {
			out.layers[i].depth = r.u16();
			counts[i] = r.u16();
			r.u32();
			if (i > 0 && out.layers[i].depth <= out.layers[i - 1].depth) {
				corrupt("order of depths");
			}
		}
		for (std::size_t i = 0; i < out.layers.size(); ++i) {
			auto &keys = out.layers[i].keys;
			keys.resize(r.count(counts[i], 12));
			for (std::size_t k = 0; k < keys.size(); ++k) {
				MovieKey &key = keys[k];
				key.frame = r.u16();
				key.thing = r.u16();
				key.matrix = r.u16();
				key.color = r.u16();
				const std::uint16_t name = r.u16();
				if (name != kNone) {
					key.name = name;
				}
				if (r.u16() != 0) {
					unsupported("word A of a key");
				}
				if (key.frame >= head.frames || (k > 0 && key.frame <= keys[k - 1].frame)) {
					corrupt("order of keys");
				}
			}
		}
		out.code.resize(r.count(head.coded, 12));
		std::vector<std::uint16_t> codes(head.coded);
		for (std::size_t i = 0; i < out.code.size(); ++i) {
			out.code[i].frame = r.u16();
			codes[i] = r.u16();
			r.u32();
			const std::uint16_t label = r.u16();
			r.u16();
			if (label != kNone) {
				out.code[i].label = label;
			}
			if (out.code[i].frame >= head.frames) {
				corrupt("frame of code");
			}
		}
		for (std::size_t i = 0; i < out.code.size(); ++i) {
			std::vector<std::uint32_t> sizes(r.count(codes[i], 8));
			for (auto &size : sizes) {
				size = r.u32();
				r.u32();
			}
			for (const std::uint32_t size : sizes) {
				out.code[i].codes.push_back(copy(r.bytes(size)));
			}
		}
		return out;
	}

	void readButtons(Reader &r, std::size_t number) {
		std::vector<std::size_t> handlers(r.count(number, 12));
		for (auto &count : handlers) {
			r.u32();
			r.u32();
			count = r.u32() & 0xFFFF;
		}
		for (const std::size_t count : handlers) {
			MovieButton button;
			button.states = readTimeline(r, readHead(r));
			std::vector<std::uint32_t> sizes(r.count(count, 16));
			button.handlers.resize(count);
			for (std::size_t i = 0; i < count; ++i) {
				sizes[i] = r.u32();
				r.u32();
				button.handlers[i].condition = r.u32();
				r.u32();
			}
			for (std::size_t i = 0; i < count; ++i) {
				button.handlers[i].code = copy(r.bytes(sizes[i]));
			}
			movie_.buttons.push_back(std::move(button));
		}
	}

	void checkString(std::optional<std::uint16_t> offset) const {
		if (offset && (*offset >= movie_.strings.size() || (*offset > 0 && movie_.strings[*offset - 1u] != 0))) {
			corrupt("string");
		}
	}

	// thing: what it is in the dictionary. Nothing it holds may come after.
	void checkTimeline(const Timeline &timeline, std::size_t thing) const {
		for (const MovieLayer &layer : timeline.layers) {
			for (const MovieKey &key : layer.keys) {
				if (key.thing >= thing || key.matrix >= movie_.matrices.size() || key.color >= movie_.colors.size()) {
					corrupt("key");
				}
				checkString(key.name);
			}
		}
		for (const FrameCode &code : timeline.code) {
			checkString(code.label);
		}
	}

	void check() const {
		if (!movie_.strings.empty() && movie_.strings.back() != 0) {
			corrupt("end of the strings");
		}
		std::vector<bool> clips(movie_.clips.size()), buttons(movie_.buttons.size());
		for (std::size_t i = 0; i < movie_.dictionary.size(); ++i) {
			const auto [kind, index] = movie_.dictionary[i];
			const std::size_t limit = kind == ThingKind::Shape	  ? movie_.shapes.size()
									  : kind == ThingKind::Font	  ? fontNames_
									  : kind == ThingKind::Text	  ? movie_.texts.size()
									  : kind == ThingKind::Button ? movie_.buttons.size()
									  : kind == ThingKind::Clip	  ? movie_.clips.size()
																  : std::size_t{index} + 1;
			if (index >= limit) {
				corrupt("dictionary");
			}
			if (kind == ThingKind::Clip) {
				checkTimeline(movie_.clips[index], i);
				clips[index] = true;
			} else if (kind == ThingKind::Button) {
				checkTimeline(movie_.buttons[index].states, i);
				buttons[index] = true;
			}
		}
		// One that the dictionary lacks would not have been checked.
		if (std::ranges::contains(clips, false) || std::ranges::contains(buttons, false)) {
			corrupt("thing that is not in the dictionary");
		}
		checkTimeline(movie_.main, movie_.dictionary.size());
		for (const TextField &text : movie_.texts) {
			checkString(text.variable);
			checkString(text.firstString);
			if (text.firstText > movie_.hashes.size() || text.font >= fonts_) {
				corrupt("text");
			}
		}
	}

	std::span<const std::byte> entry_;
	std::size_t at_;
	std::size_t textures_;
	std::size_t fonts_;
	std::size_t fontNames_ = 0;
	Movie movie_;
};

MovieFont readFont(std::span<const std::byte> entry, std::size_t at, std::size_t textures) {
	if (at > entry.size()) {
		corrupt("font");
	}
	Reader object(entry, at, entry.size());
	MovieFont font;
	font.hash = object.u32();
	const std::size_t info = object.u32(), meshAt = object.u32();
	if (info > entry.size() || meshAt > entry.size()) {
		corrupt("font");
	}
	Reader r(entry, info, entry.size());
	r.u32();
	r.u32();
	const std::size_t count = r.u32() & 0xFFFF;
	r.u32();
	font.size = r.u16();
	r.u16();
	const bool scalable = r.u32() != 0;
	r.bytes(12 + 4);
	if (scalable != (font.size == 0)) {
		unsupported("font size");
	}
	r.bytes(r.count(count, 16) * 16);  // shapes and layers
	font.glyphs.resize(r.count(count, 2));
	for (Glyph &glyph : font.glyphs) {
		glyph.advance = r.s16();
	}
	r.align();
	for (std::size_t i = 0; i < count; ++i) {
		font.glyphs[i].code = r.u16();
		if (i > 0 && font.glyphs[i].code <= font.glyphs[i - 1].code) {
			corrupt("order of glyphs");
		}
	}
	const auto meshes = readMeshes(entry, meshAt, entry.size(), textures);
	if (meshes.size() != count) {
		corrupt("number of glyphs");
	}
	for (std::size_t i = 0; i < count; ++i) {
		if (meshes[i].size() != 1 || meshes[i][0].primitive != kRectangles || meshes[i][0].surface.vertices.size() != 2 ||
			!meshes[i][0].surface.texture) {
			unsupported("glyph that is not one rectangle");
		}
		const Surface &surface = meshes[i][0].surface;
		if (i > 0 && *surface.texture != font.texture) {
			unsupported("font of several textures");
		}
		font.texture = *surface.texture;
		font.glyphs[i].corners = {surface.vertices[0], surface.vertices[1]};
	}
	return font;
}

std::vector<std::size_t> readList(std::span<const std::byte> entry, std::size_t number, std::size_t at) {
	if (number == 0) {
		return {};
	}
	if (at > entry.size()) {
		corrupt("list");
	}
	Reader r(entry, at, entry.size());
	std::vector<std::size_t> out(r.count(number, 4));
	for (std::size_t i = 0; i < out.size(); ++i) {
		out[i] = r.u32();
		if (i > 0 && out[i] <= out[i - 1]) {
			corrupt("order of a list");
		}
	}
	if (out.back() >= entry.size()) {
		corrupt("list");
	}
	return out;
}

MovieLibrary readLibrary(std::span<const std::byte> entry) {
	if (entry.size() < kLibraryHead) {
		corrupt("shorter than its header");
	}
	const auto movies = readList(entry, le32(entry, 0x08), le32(entry, 0x0C));
	const auto textures = readList(entry, le32(entry, 0x10), le32(entry, 0x14));
	const auto fonts = readList(entry, le32(entry, 0x1C), le32(entry, 0x18));
	MovieLibrary out;
	// Records are packed, up to the list of fonts.
	const std::size_t end = le32(entry, 0x18);
	for (std::size_t i = 0; i < textures.size(); ++i) {
		const std::size_t next = i + 1 < textures.size() ? textures[i + 1] : end;
		if (next <= textures[i] || next > entry.size()) {
			corrupt("texture outside its region");
		}
		out.textures.push_back({textures[i], next - textures[i]});
	}
	for (const std::size_t at : fonts) {
		out.fonts.push_back(readFont(entry, at, textures.size()));
	}
	for (const std::size_t at : movies) {
		out.movies.push_back(MovieReader(entry, at, textures.size(), fonts.size()).read());
	}
	return out;
}

}  // namespace

std::expected<MovieLibrary, Error> parseMovies(std::span<const std::byte> entry) {
	try {
		return readLibrary(entry);
	} catch (const Failure &failure) {
		return std::unexpected(failure.error);
	}
}

}  // namespace socom::formats
