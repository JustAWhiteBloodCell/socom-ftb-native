// Libraries of movies made in a test.
#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "formats/bytes.h"

namespace built {

using Bytes = std::vector<std::byte>;

class Out {
public:
	Out &u32(std::uint32_t v) { return put(v, 4); }
	Out &u16(std::uint32_t v) { return put(v, 2); }
	Out &words(std::initializer_list<std::uint32_t> values) {
		for (const std::uint32_t v : values) {
			put(v, 4);
		}
		return *this;
	}
	Out &halves(std::initializer_list<int> values) {
		for (const int v : values) {
			put(static_cast<std::uint32_t>(v) & 0xFFFF, 2);
		}
		return *this;
	}
	Out &f32(float v) { return put(std::bit_cast<std::uint32_t>(v), 4); }
	Out &text(const std::string &s) {
		for (const char c : s) {
			bytes.push_back(static_cast<std::byte>(c));
		}
		return *this;
	}
	Out &align(std::size_t to) {
		while (bytes.size() % to != 0) {
			bytes.push_back(std::byte{0});
		}
		return *this;
	}
	Out &add(const Bytes &more) {
		bytes.insert(bytes.end(), more.begin(), more.end());
		return *this;
	}
	void set(std::size_t at, std::uint32_t v) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes[at + i] = static_cast<std::byte>(v >> (8 * i));
		}
	}
	Bytes bytes;

private:
	Out &put(std::uint32_t v, std::size_t size) {
		for (std::size_t i = 0; i < size; ++i) {
			bytes.push_back(static_cast<std::byte>(v >> (8 * i)));
		}
		return *this;
	}
};

inline constexpr std::uint32_t kStale = 0x05ABCDEF;  // what the disc has where pointers were

struct MeshDef {
	std::uint32_t primitive, texture, color;
	std::vector<std::array<float, 4>> vertices;  // u, v of 0 to 1, x, y
};

inline Bytes meshes(const std::vector<std::vector<MeshDef>> &defs) {
	Out out;
	out.words({3, static_cast<std::uint32_t>(defs.size()), 16, 0xCEE});
	const std::size_t list = out.bytes.size();
	for (std::size_t i = 0; i < defs.size(); ++i) {
		out.u32(0);
	}
	const auto here = [&] { return static_cast<std::uint32_t>(out.bytes.size()); };
	for (std::size_t i = 0; i < defs.size(); ++i) {
		out.align(16);
		out.set(list + 4 * i, here());
		out.words({static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(defs[i].size()), here() + 16, 0xEEEEEEEE});
		const std::size_t surfaces = out.bytes.size();
		for (std::size_t k = 0; k < defs[i].size(); ++k) {
			out.u32(0);
		}
		for (std::size_t k = 0; k < defs[i].size(); ++k) {
			const MeshDef &def = defs[i][k];
			const bool textured = def.texture != 0xFFFFFFFF;
			out.set(surfaces + 4 * k, here());
			out.words({def.primitive, textured ? 0x182u : 0x180u, here() + 24, static_cast<std::uint32_t>(def.vertices.size()), def.texture, def.color});
			for (const auto &[u, v, x, y] : def.vertices) {
				if (textured) {
					out.halves({static_cast<int>(u * 32768), static_cast<int>(v * 32768)});
				}
				out.f32(x).f32(y).f32(0);
			}
		}
	}
	return out.align(16).bytes;
}

struct KeyDef {
	int frame, thing, matrix, color, name = -1;
};
struct TimelineDef {
	int frames = 1;
	std::vector<std::pair<int, std::vector<KeyDef>>> layers;  // by depth
	std::array<int, 4> box{};
	std::vector<std::tuple<int, int, std::string>> code;  // frame, label, code
};

inline void head(Out &out, const TimelineDef &t) {
	out.halves({t.frames, static_cast<int>(t.layers.size()), static_cast<int>(t.code.size()), t.box[0], t.box[1], t.box[2], t.box[3], 0}).words({kStale, kStale});
}

inline void body(Out &out, const TimelineDef &t) {
	for (const auto &[depth, keys] : t.layers) {
		out.halves({depth, static_cast<int>(keys.size())}).u32(kStale);
	}
	for (const auto &[depth, keys] : t.layers) {
		for (const KeyDef &k : keys) {
			out.halves({k.frame, k.thing, k.matrix, k.color, k.name, 0});
		}
	}
	for (const auto &[frame, label, code] : t.code) {
		out.halves({frame, 1}).u32(kStale).halves({label, 0});
	}
	for (const auto &[frame, label, code] : t.code) {
		out.u32(static_cast<std::uint32_t>(code.size())).u32(kStale).text(code).align(4);
	}
}

struct TextDef {
	int variable = -1, firstString = -1, firstHash = 0, font = 0, size = 200;
	std::uint32_t color = 0xFFFFFFFF;
	int right = 1000, flags = 0;
};

struct MovieDef {
	std::uint32_t hash = 0x11223344;
	std::vector<std::pair<int, int>> dictionary{{0, 0}};
	std::vector<std::vector<MeshDef>> shapes;
	std::vector<TextDef> texts;
	std::vector<std::pair<TimelineDef, std::vector<std::pair<std::uint32_t, std::string>>>> buttons;
	std::vector<TimelineDef> clips;
	TimelineDef main;
	std::vector<std::array<int, 6>> matrices{{65536, 0, 0, 65536, 0, 0}};
	std::vector<std::array<int, 4>> colors{{256, 256, 256, 256}};
	std::string strings;
	std::vector<std::uint32_t> hashes;
	bool shareMeshes = false;  // all shapes get the first one's
};

inline Bytes movie(const MovieDef &m) {
	const auto n = [](const auto &list) { return static_cast<std::uint32_t>(list.size()); };
	Out out;
	out.words({30u << 24 | 4, 5440u << 16 | 9600, n(m.dictionary), kStale, n(m.shapes), kStale, 0, 0, 0, 0, n(m.texts), kStale, n(m.buttons), kStale,
			   n(m.clips), kStale, kStale, 0x66660000u | n(m.matrices), kStale, 0x66660000u | n(m.colors), kStale, 0x66660000u | n(m.strings), kStale, 0, 0x77FF0000, kStale,
			   0x77FF0000u | n(m.hashes)});
	for (const auto &[kind, index] : m.dictionary) {
		out.halves({kind, index});
	}
	for (std::size_t i = 0; i < m.shapes.size(); ++i) {
		out.halves({static_cast<int>(i + 1), static_cast<int>(m.shapes[i].size())}).u32(kStale);
	}
	for (const auto &shape : m.shapes) {
		for (const MeshDef &layer : shape) {
			out.u32(layer.color).halves({-1, 0});
		}
	}
	for (const TextDef &t : m.texts) {
		out.halves({t.variable, 0, t.firstHash != 0 ? 0 : t.firstString, t.firstHash, t.font, t.size}).u32(t.color);
		out.halves({0, 0, 0, 0, -60, -40, -40, t.right, 400, t.flags});
	}
	for (const auto &[states, handlers] : m.buttons) {
		out.words({kStale, kStale, n(handlers)});
	}
	for (const auto &[states, handlers] : m.buttons) {
		head(out, states);
		body(out, states);
		for (const auto &[condition, code] : handlers) {
			out.words({n(code), kStale, condition, kStale});
		}
		for (const auto &[condition, code] : handlers) {
			out.text(code).align(4);
		}
	}
	for (const TimelineDef &t : m.clips) {
		head(out, t);
	}
	for (const TimelineDef &t : m.clips) {
		body(out, t);
	}
	head(out, m.main);
	body(out, m.main);
	for (const auto &[a, b, c, d, x, y] : m.matrices) {
		out.words({static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b), static_cast<std::uint32_t>(c), static_cast<std::uint32_t>(d)}).halves({x, y});
	}
	for (const auto &[r, g, b, a] : m.colors) {
		out.halves({r, g, b, a});
	}
	out.text(m.strings).align(4);
	for (const std::uint32_t h : m.hashes) {
		out.u32(h);
	}
	out.align(16);
	std::vector<std::vector<MeshDef>> all{{{6, 0xFFFFFFFF, 0, {{0, 0, 0, 0}, {0, 0, 9600, 5440}}}}};
	all.insert(all.end(), m.shapes.begin(), m.shapes.end());
	Out mesh;
	mesh.add(meshes(all));
	for (std::size_t i = 2; m.shareMeshes && i < all.size(); ++i) {
		mesh.set(16 + 4 * i, socom::formats::le32(mesh.bytes, 16 + 4));
	}
	Out whole;
	whole.words({m.hash, static_cast<std::uint32_t>(out.bytes.size() + mesh.bytes.size()), 0, 0, static_cast<std::uint32_t>(out.bytes.size()), 0, 0, 0});
	return whole.add(out.bytes).add(mesh.bytes).bytes;
}

struct FontDef {
	int size = 200;
	std::vector<std::pair<int, int>> glyphs;  // code, advance
};

// A font's contents, and where its object's three offsets are to be set.
inline Bytes library(const std::vector<MovieDef> &movies, const std::vector<FontDef> &fonts) {
	Out out;
	out.words({16, 0, static_cast<std::uint32_t>(movies.size()), 0, 1, 0x28, 0, static_cast<std::uint32_t>(fonts.size()), 0, 0}).u32(0x40).align(64);
	// One texture record. Nothing here looks into it.
	out.add(Bytes(0x40));
	out.set(0x18, static_cast<std::uint32_t>(out.bytes.size()));
	const std::size_t fontList = out.bytes.size();
	for (std::size_t i = 0; i < fonts.size(); ++i) {
		out.u32(0);
	}
	const auto here = [&] { return static_cast<std::uint32_t>(out.bytes.size()); };
	for (std::size_t i = 0; i < fonts.size(); ++i) {
		const FontDef &f = fonts[i];
		const auto count = static_cast<std::uint32_t>(f.glyphs.size());
		const std::uint32_t info = here();
		out.words({0x3BA3D70A, 0xFFFF, count, 0, 0x40000u | static_cast<std::uint32_t>(f.size), f.size == 0 ? 1u : 0u, 0, kStale, kStale, kStale});
		for (std::uint32_t g = 0; g < count; ++g) {
			out.halves({static_cast<int>(g), 1}).u32(kStale);
		}
		for (std::uint32_t g = 0; g < count; ++g) {
			out.u32(0xFFFFFFFF).halves({-1, 0});
		}
		for (const auto &[code, advance] : f.glyphs) {
			out.halves({advance});
		}
		out.align(4);
		for (const auto &[code, advance] : f.glyphs) {
			out.halves({code});
		}
		out.align(16);
		std::vector<std::vector<MeshDef>> defs;
		for (const auto &[code, advance] : f.glyphs) {
			defs.push_back({{6, 0, 0xFFFFFFFF, {{0, 1, 0, -100}, {0.5f, 0.5f, static_cast<float>(advance), 0}}}});
		}
		const std::uint32_t mesh = here();
		out.add(meshes(defs));
		out.set(fontList + 4 * i, here());
		out.words({0xF0F0F0F0, info, mesh, 0});
	}
	std::vector<std::uint32_t> at;
	for (const MovieDef &m : movies) {
		at.push_back(here());
		out.add(movie(m));
	}
	out.set(0x0C, here());
	for (const std::uint32_t a : at) {
		out.u32(a);
	}
	out.align(16);
	out.set(4, here());
	return out.add(Bytes(16)).bytes;
}

inline const FontDef kFont{200, {{' ', 60}, {'#', 100}, {'$', 100}, {'A', 100}, {'B', 120}, {0xE9, 80}, {0x2122, 140}}};
inline const FontDef kScalable{0, {{'A', 420}, {'B', 500}}};

inline MeshDef triangle(std::uint32_t color, std::uint32_t texture = 0xFFFFFFFF) {
	return {3, texture, color, {{0, 0, 0, 0}, {1, 0, 100, 0}, {0, 1, 0, 100}}};
}

inline Bytes texts(const std::vector<std::pair<std::uint32_t, std::string>> &rows) {
	Out out;
	out.add(Bytes(0x90));
	std::vector<std::uint32_t> at;
	for (const auto &[hash, text] : rows) {
		at.push_back(static_cast<std::uint32_t>(out.bytes.size()));
		out.text(text).text(std::string(1, '\0'));
	}
	out.set(0x20, static_cast<std::uint32_t>(out.bytes.size() - 0x90));
	out.align(16);
	out.set(0x28, static_cast<std::uint32_t>(out.bytes.size()));
	for (std::size_t i = 0; i < rows.size(); ++i) {
		out.words({rows[i].first, at[i]});
	}
	out.set(0x2C, static_cast<std::uint32_t>(out.bytes.size()));
	out.set(0x34, static_cast<std::uint32_t>(8 * rows.size()));
	return out.bytes;
}

}  // namespace built
