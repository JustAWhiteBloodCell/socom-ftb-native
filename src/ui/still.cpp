#include "ui/code.h"

#include <algorithm>
#include <cmath>
#include <functional>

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

class Painter {
public:
	using ValueOf = std::function<std::optional<std::string>(std::string_view)>;

	Painter(const formats::MovieLibrary &library, const Movie &movie, const formats::Texts *texts, ValueOf values, const Player::Window *window = nullptr)
		: library_(library), movie_(movie), texts_(texts), values_(std::move(values)), window_(window) {}

	// One of the two says what clips are like.
	std::expected<std::vector<Draw>, Error> draw(const Still *still, const Instance *root) {
		still_ = still;
		timeline(movie_.main, still != nullptr ? still->frame : root->frame, {}, {256, 256, 256, 256}, "", root);
		if (tooMuch_) {
			return std::unexpected(Error{formats::ErrorCode::Unsupported, "movie shows more than is sensible"});
		}
		return std::move(draws_);
	}

	Laid lay(const formats::TextField &field, std::string_view text, const std::optional<Lines> &only) const {
		return layOut(library_.fonts[field.font], field, text, [&](std::string_view name) -> std::optional<float> {
			const Timeline *clip = picture(name);
			return clip == nullptr ? std::nullopt : std::optional(static_cast<float>(clip->box[2] - clip->box[0]));
		}, only);
	}

private:
	// instance: of this timeline, if a player has it.
	void timeline(const Timeline &one, std::uint16_t frame, const MovieMatrix &matrix, const Tint &tint, const std::string &path,
				  const Instance *instance) {
		for (std::size_t at = 0; at < one.layers.size(); ++at) {
			const formats::MovieLayer &layer = one.layers[at];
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
			const MovieMatrix &placed = movie_.matrices[key->matrix];
			Tint color{};
			for (std::size_t i = 0; i < 4; ++i) {
				color[i] = std::clamp(tint[i] * movie_.colors[key->color][i] >> 8, 0, kMaxTint);
			}
			++depth_;
			switch (kind) {
			case ThingKind::Shape: shape(index, product(matrix, placed), color); break;
			case ThingKind::Text: text(movie_.texts[index], product(matrix, placed), color); break;
			case ThingKind::Clip:
			case ThingKind::Button: {
				const Timeline &inner = kind == ThingKind::Clip ? movie_.clips[index] : movie_.buttons[index].states;
				const std::string here = path.empty() ? std::to_string(layer.depth) : path + "/" + std::to_string(layer.depth);
				if (instance == nullptr) {
					fromStill(inner, product(matrix, placed), color, here);
				} else {
					fromPlayer(inner, matrix, placed, color, here, *instance, at);
				}
				break;
			}
			default: break;
			}
			--depth_;
		}
	}

	void fromStill(const Timeline &inner, const MovieMatrix &matrix, Tint tint, const std::string &path) {
		ClipState state;
		if (still_ != nullptr) {
			if (const auto found = still_->clips.find(path); found != still_->clips.end()) {
				state = found->second;
			}
		}
		tint[3] = std::min(tint[3] * std::min<int>(state.alpha, 256) >> 8, kMaxTint);
		timeline(inner, state.frame, matrix, tint, path, nullptr);
	}

	void fromPlayer(const Timeline &inner, const MovieMatrix &matrix, MovieMatrix placed, Tint tint, const std::string &path, const Instance &parent,
					std::size_t layer) {
		const auto child = std::ranges::lower_bound(parent.children, layer, {}, &Instance::layer);
		if (child == parent.children.end() || child->layer != layer || !child->visible) {
			return;
		}
		// A place that code sets is one more, within the key's.
		if (child->x || child->y) {
			const double x = child->x.value_or(0) * kPixel, y = child->y.value_or(0) * kPixel;
			placed.x += placed.a * x + placed.c * y;
			placed.y += placed.b * x + placed.d * y;
		}
		// A scale that code sets is in place of the key's, along the same direction.
		const auto stretch = [](double &p, double &q, double percent) {
			const double length = std::hypot(p, q);
			p = length > 0 ? p / length * percent / 100 : percent / 100;
			q = length > 0 ? q / length * percent / 100 : 0;
		};
		if (child->scaleX) {
			stretch(placed.a, placed.b, *child->scaleX);
		}
		if (child->scaleY) {
			stretch(placed.d, placed.c, *child->scaleY);
		}
		if (child->alpha) {
			tint[3] = tint[3] * static_cast<int>(*child->alpha * 256 / 100) >> 8;
		}
		timeline(inner, child->frame, product(matrix, placed), tint, path, &*child);
	}

	void shape(std::size_t index, const MovieMatrix &m, const Tint &tint) {
		// The game leaves out what its keys make clear, but not what only becomes so by its own color.
		if (tint[3] == 0) {
			return;
		}
		for (const formats::Surface &surface : movie_.shapes[index]) {
			Draw draw{surface.texture, tinted(surface.color, tint), {}};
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

	std::string shown(const formats::TextField &field) const {
		if (field.variable) {
			if (auto value = values_(movie_.string(*field.variable))) {
				return std::move(*value);
			}
		}
		if (field.firstString) {
			return std::string(movie_.string(*field.firstString));
		}
		if (field.firstText != 0 && texts_ != nullptr) {
			return std::string(texts_->find(movie_.hashes[field.firstText - 1u]).value_or(std::string_view{}));
		}
		return {};
	}

	std::optional<Lines> linesOf(const formats::TextField &field) const {
		return window_ != nullptr && field.variable && plainName(movie_.string(*field.variable)) == window_->variable ? std::optional(window_->lines) : std::nullopt;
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
		const Laid laid = lay(field, shown(field), linesOf(field));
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
		if (tint[3] != 0 && !laid.glyphs.empty()) {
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
			// Whatever its box is: half a line under the field.
			const double y = (static_cast<double>(placed.line) + 0.5) * field.size;
			inPicture_ = true;
			timeline(*clip, 0, product(m, {1, 0, 0, 1, x, y}), tint, "{" + placed.name, nullptr);
			inPicture_ = false;
		}
	}

	const formats::MovieLibrary &library_;
	const Movie &movie_;
	const formats::Texts *texts_;
	ValueOf values_;
	const Player::Window *window_;
	const Still *still_ = nullptr;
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
	const auto values = [&](std::string_view name) -> std::optional<std::string> {
		const auto found = still.values.find(std::string(name));
		return found == still.values.end() ? std::nullopt : std::optional(found->second);
	};
	return Painter(library, movie, texts, values).draw(&still, nullptr);
}

std::expected<std::vector<Draw>, Error> Player::draw(const PlayerState &state, const Host &host, const Window *window) const {
	const auto values = [&](std::string_view name) -> std::optional<std::string> {
		if (const auto given = host.get(plainName(name))) {
			return toText(*given);
		}
		const auto found = state.variables.find(plainName(name));
		return found == state.variables.end() ? std::nullopt : std::optional(toText(found->second));
	};
	return Painter(library_, movie_, texts_, values, window).draw(nullptr, &state.root);
}

std::optional<std::size_t> Player::linesOf(std::string_view variable, std::string_view text) const {
	const auto field = std::ranges::find_if(movie_.texts, [&](const formats::TextField &one) {
		return one.variable && plainName(movie_.string(*one.variable)) == variable;
	});
	if (field == movie_.texts.end()) {
		return std::nullopt;
	}
	return Painter(library_, movie_, texts_, [](std::string_view) { return std::nullopt; }).lay(*field, text, std::nullopt).lines;
}

}  // namespace socom::ui
