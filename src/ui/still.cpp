#include "ui/still.h"

#include <algorithm>
#include <cmath>

namespace socom::ui {

namespace {

using formats::Movie;
using formats::MovieKey;
using formats::MovieMatrix;
using formats::ThingKind;
using formats::Timeline;
using Tint = std::array<int, 4>;  // 256 is 1

// Menus have some hundreds. A hostile movie can ask for any number, as clips hold clips.
constexpr std::size_t kMaxSteps = 1u << 16;
constexpr std::size_t kMaxVertices = 1u << 20;
constexpr int kMaxDepth = 64;
constexpr int kMaxTint = 0xFFFF;  // times a stored color, still an int
constexpr double kPixel = 20;

// From the space of inner to the one that outer leads to.
MovieMatrix product(const MovieMatrix &outer, const MovieMatrix &inner) {
	return {outer.a * inner.a + outer.c * inner.b, outer.b * inner.a + outer.d * inner.b,
			outer.a * inner.c + outer.c * inner.d, outer.b * inner.c + outer.d * inner.d,
			outer.a * inner.x + outer.c * inner.y + outer.x, outer.b * inner.x + outer.d * inner.y + outer.y};
}

formats::Color tinted(const formats::Color &color, const Tint &tint) {
	formats::Color out{};
	for (std::size_t i = 0; i < 4; ++i) {
		// In these two steps, each cut, as the game's colors show.
		out[i] = static_cast<std::uint8_t>(std::min(color[i] * (tint[i] * 255 >> 8) / 255, 255));
	}
	return out;
}

double onPixel(double value) { return std::round(value / kPixel) * kPixel; }

const MovieKey *keyAt(const formats::MovieLayer &layer, std::uint16_t frame) {
	const auto after = std::ranges::upper_bound(layer.keys, frame, {}, &MovieKey::frame);
	return after == layer.keys.begin() ? nullptr : &*std::prev(after);
}

class Stage {
public:
	Stage(const formats::MovieLibrary &library, const Movie &movie, const formats::Texts *texts, const Still &still)
		: library_(library), movie_(movie), texts_(texts), still_(still) {}

	std::expected<std::vector<Draw>, Error> draw() {
		timeline(movie_.main, still_.frame, {}, {256, 256, 256, 256}, "");
		if (tooMuch_) {
			return std::unexpected(Error{formats::ErrorCode::Unsupported, "movie shows more than is sensible"});
		}
		return std::move(draws_);
	}

private:
	void timeline(const Timeline &one, std::uint16_t frame, const MovieMatrix &matrix, const Tint &tint, const std::string &path) {
		for (const formats::MovieLayer &layer : one.layers) {
			const MovieKey *key = keyAt(layer, frame);
			if (key == nullptr) {
				continue;
			}
			if (++steps_ > kMaxSteps || depth_ >= kMaxDepth) {
				tooMuch_ = true;
			}
			if (tooMuch_) {
				return;
			}
			const auto [kind, index] = movie_.dictionary[key->thing];
			const MovieMatrix own = product(matrix, movie_.matrices[key->matrix]);
			Tint color{};
			for (std::size_t i = 0; i < 4; ++i) {
				color[i] = std::clamp(tint[i] * movie_.colors[key->color][i] >> 8, 0, kMaxTint);
			}
			const std::string here = path.empty() ? std::to_string(layer.depth) : path + "/" + std::to_string(layer.depth);
			++depth_;
			switch (kind) {
			case ThingKind::Shape: shape(index, own, color); break;
			case ThingKind::Text: text(movie_.texts[index], own, color); break;
			case ThingKind::Clip: nested(movie_.clips[index], own, color, here); break;
			case ThingKind::Button: nested(movie_.buttons[index].states, own, color, here); break;
			default: break;
			}
			--depth_;
		}
	}

	void nested(const Timeline &one, const MovieMatrix &matrix, Tint tint, const std::string &path) {
		const auto found = still_.clips.find(path);
		const ClipState state = found == still_.clips.end() ? ClipState{} : found->second;
		tint[3] = std::min(tint[3] * std::min<int>(state.alpha, 256) >> 8, kMaxTint);
		timeline(one, state.frame, matrix, tint, path);
	}

	void shape(std::size_t index, const MovieMatrix &m, const Tint &tint) {
		for (const formats::Surface &surface : movie_.shapes[index]) {
			Draw draw{surface.texture, tinted(surface.color, tint), {}};
			// The game leaves out what cannot be seen.
			if (draw.color[3] == 0) {
				continue;
			}
			vertices_ += surface.vertices.size();
			if (vertices_ > kMaxVertices) {
				tooMuch_ = true;
				return;
			}
			draw.vertices.reserve(surface.vertices.size());
			for (const formats::SurfaceVertex &v : surface.vertices) {
				draw.vertices.push_back({static_cast<float>(m.a * static_cast<double>(v.x) + m.c * static_cast<double>(v.y) + m.x),
										 static_cast<float>(m.b * static_cast<double>(v.x) + m.d * static_cast<double>(v.y) + m.y), v.u, v.v});
			}
			draws_.push_back(std::move(draw));
		}
	}

	std::string_view shown(const formats::TextField &field) const {
		if (field.variable) {
			if (const auto found = still_.values.find(std::string(movie_.string(*field.variable))); found != still_.values.end()) {
				return found->second;
			}
		}
		if (field.firstString) {
			return movie_.string(*field.firstString);
		}
		if (field.firstText != 0 && texts_ != nullptr) {
			return texts_->find(movie_.hashes[field.firstText - 1u]).value_or(std::string_view{});
		}
		return {};
	}

	// A clip that some key of the main timeline has a name for.
	const Timeline *picture(std::string_view name) const {
		// A text in a picture has none, or it could show itself.
		if (inPicture_) {
			return nullptr;
		}
		for (const formats::MovieLayer &layer : movie_.main.layers) {
			for (const MovieKey &key : layer.keys) {
				const auto [kind, index] = movie_.dictionary[key.thing];
				if (key.name && kind == ThingKind::Clip && movie_.string(*key.name) == name) {
					return &movie_.clips[index];
				}
			}
		}
		return nullptr;
	}

	void text(const formats::TextField &field, const MovieMatrix &m, const Tint &tint) {
		const formats::MovieFont &font = library_.fonts[field.font];
		const Laid laid = layOut(font, field, shown(field), [&](std::string_view name) -> std::optional<float> {
			const Timeline *clip = picture(name);
			return clip == nullptr ? std::nullopt : std::optional(static_cast<float>(clip->box[2] - clip->box[0]));
		});
		const formats::Color color = tinted(field.color, tint);
		MovieMatrix base = m;
		base.x += m.c * field.size;
		base.y += m.d * field.size;
		// Fonts that are pictures at their size stand on whole pixels.
		if (font.size != 0) {
			base.x = onPixel(base.x);
			base.y = onPixel(base.y);
		}
		vertices_ += laid.glyphs.size() * 6;
		if (vertices_ > kMaxVertices || (steps_ += laid.pictures.size()) > kMaxSteps) {
			tooMuch_ = true;
			return;
		}
		if (color[3] != 0 && !laid.glyphs.empty()) {
			Draw draw{font.texture, color, {}};
			draw.vertices.reserve(laid.glyphs.size() * 6);
			for (const PlacedGlyph &placed : laid.glyphs) {
				const auto &[low, high] = font.glyphs[placed.glyph].corners;
				const auto corner = [&](const formats::SurfaceVertex &across, const formats::SurfaceVertex &down) {
					const double x = static_cast<double>(placed.x + across.x * laid.scale), y = static_cast<double>(placed.y + down.y * laid.scale);
					return Vertex{static_cast<float>(base.a * x + base.c * y + base.x), static_cast<float>(base.b * x + base.d * y + base.y), across.u, down.v};
				};
				for (const Vertex &v : {corner(low, low), corner(high, low), corner(high, high), corner(low, low), corner(high, high), corner(low, high)}) {
					draw.vertices.push_back(v);
				}
			}
			draws_.push_back(std::move(draw));
		}
		for (const PlacedPicture &placed : laid.pictures) {
			const Timeline *clip = picture(placed.name);
			const double x = static_cast<double>(placed.x) - clip->box[0];
			const double y = static_cast<double>(placed.line) * field.size - clip->box[1];
			inPicture_ = true;
			timeline(*clip, 0, product(m, {1, 0, 0, 1, x, y}), tint, "{" + placed.name);
			inPicture_ = false;
		}
	}

	const formats::MovieLibrary &library_;
	const Movie &movie_;
	const formats::Texts *texts_;
	const Still &still_;
	std::vector<Draw> draws_;
	std::size_t steps_ = 0;
	std::size_t vertices_ = 0;
	int depth_ = 0;
	bool inPicture_ = false;
	bool tooMuch_ = false;
};

}  // namespace

std::expected<std::vector<Draw>, Error> drawStill(const formats::MovieLibrary &library, const formats::Movie &movie, const formats::Texts *texts,
												  const Still &still) {
	return Stage(library, movie, texts, still).draw();
}

}  // namespace socom::ui
