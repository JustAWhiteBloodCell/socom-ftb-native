#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "assets/library.h"
#include "render/renderer.h"

namespace socom::apps {

inline render::Blend blendOf(std::uint8_t mode) {
	switch (mode) {
	case 0: return render::Blend::AddPlain;
	case 2: return render::Blend::Mix;
	case 4: return render::Blend::Add;
	case 5: return render::Blend::Subtract;
	default: return render::Blend::None;
	}
}

// An asset's triangles and textures in the renderer's terms.
struct Drawable {
	std::vector<render::Vertex> vertices;
	std::map<std::uint32_t, render::Texture> textures;
	std::vector<render::Batch> batches;
	std::vector<std::size_t> source;  // of each batch, its place in the model
	std::size_t late = 0;             // the first of the batches that are drawn at the end

	// Puts the late batches in order, the farthest first.
	void sort(const assets::Asset &asset, const std::array<float, 3> &eye) {
		const auto distance = [&](std::size_t i) {
			float sum = 0;
			for (std::size_t axis = 0; axis < 3; ++axis) {
				const float d = asset.model.batches[i].material.middle[axis] - eye[axis];
				sum += d * d;
			}
			return sum;
		};
		std::vector<std::pair<std::size_t, render::Batch>> end;
		for (std::size_t i = late; i < batches.size(); ++i) {
			end.emplace_back(source[i], batches[i]);
		}
		std::ranges::stable_sort(end, [&](const auto &a, const auto &b) { return distance(a.first) > distance(b.first); });
		for (std::size_t i = late; i < batches.size(); ++i) {
			std::tie(source[i], batches[i]) = end[i - late];
		}
	}

	// Moves the textures that move. Batches are in another order than the model's, so each knows which it is.
	void scroll(const assets::Asset &asset, float seconds) {
		for (std::size_t i = 0; i < batches.size(); ++i) {
			const auto &speed = asset.model.batches[source[i]].material.scroll;
			for (std::size_t axis = 0; axis < 2; ++axis) {
				// Kept small: far from 0 a float is too coarse for coordinates.
				batches[i].material.uvShift[axis] = speed[axis] == 0 ? 0 : std::fmod(speed[axis] * seconds, 1.0f);
			}
		}
	}

	// colorsStay: nobody gives the vertices less alpha than they have.
	static std::expected<Drawable, render::Error> make(render::Renderer &renderer, const assets::Asset &asset, bool colorsStay = false) {
		Drawable out;
		out.vertices.reserve(asset.model.vertices.size());
		for (const convert::Model::Vertex &v : asset.model.vertices) {
			out.vertices.push_back({v.position, v.color, v.uv});
		}
		for (const auto &[hash, texture] : asset.textures) {
			auto made = renderer.makeTexture({{texture.picture.width, texture.picture.height}, texture.picture.rgba},
											 {render::Filter::Linear, texture.clamped[0], texture.clamped[1]});
			if (!made) {
				return std::unexpected(made.error());
			}
			out.textures.emplace(hash, std::move(*made));
		}
		std::map<std::uint32_t, bool> solid;  // textures without a pixel that is not opaque
		for (const auto &[hash, texture] : asset.textures) {
			bool &all = solid[hash] = true;
			for (std::size_t i = 3; i < texture.picture.rgba.size(); i += 4) {
				all = all && texture.picture.rgba[i] == 255;
			}
		}
		for (const convert::Model::Batch &batch : asset.model.batches) {
			const auto texture = out.textures.find(batch.material.texture);
			render::Material material{.hideClockwise = batch.material.culled, .writeDepth = batch.material.writesDepth, .fogged = batch.material.fogged, .discard = batch.cut ? render::Discard::Faint : render::Discard::Clear};
			material.blend = render::Blend::Mix;
			if (texture != out.textures.end()) {
				material.texture = &texture->second;
				material.blend = blendOf(asset.textures.at(batch.material.texture).blend);
			}
			// What covers all that is behind it looks the same, and is drawn faster, when it is said to.
			const auto opaque = [&](std::uint32_t index) { return asset.model.vertices[index].color[3] == 255; };
			if (colorsStay && (material.blend == render::Blend::Mix || material.blend == render::Blend::None) && (texture == out.textures.end() || solid[batch.material.texture]) &&
				std::ranges::all_of(std::span(asset.model.indices).subspan(batch.first, batch.count), opaque)) {
				material.blend = render::Blend::None;
				material.discard = render::Discard::Nothing;
			}
			out.batches.push_back({batch.first, batch.count, material});
		}
		// Late batches last; they are sorted for each picture.
		for (std::size_t i = 0; i < out.batches.size(); ++i) {
			out.source.push_back(i);
		}
		const auto late = std::ranges::stable_partition(out.source, [&](std::size_t i) { return !drawnLate(asset, asset.model.batches[i]); });
		out.late = out.source.size() - late.size();
		std::vector<render::Batch> sorted;
		for (const std::size_t i : out.source) {
			sorted.push_back(out.batches[i]);
		}
		out.batches = std::move(sorted);
		return out;
	}
};

// Where a transform looks from: the point it gives x, y and w of 0.
inline std::array<float, 3> eyeOf(const render::Matrix &m) {
	const std::array<std::array<float, 4>, 3> rows{{{m[0], m[4], m[8], m[12]}, {m[1], m[5], m[9], m[13]}, {m[3], m[7], m[11], m[15]}}};
	const auto determinant = [&](std::size_t a, std::size_t b, std::size_t c) {
		return rows[0][a] * (rows[1][b] * rows[2][c] - rows[1][c] * rows[2][b]) - rows[0][b] * (rows[1][a] * rows[2][c] - rows[1][c] * rows[2][a]) +
			   rows[0][c] * (rows[1][a] * rows[2][b] - rows[1][b] * rows[2][a]);
	};
	const float all = determinant(0, 1, 2);
	if (!std::isnormal(all)) {
		return {};
	}
	return {-determinant(3, 1, 2) / all, -determinant(0, 3, 2) / all, -determinant(0, 1, 3) / all};
}

}  // namespace socom::apps
