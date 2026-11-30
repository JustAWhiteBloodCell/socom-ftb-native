#include "scenery.h"

namespace socom::apps {

std::expected<Scenery, render::Error> Scenery::make(render::Renderer &renderer, const assets::Asset &level, const assets::Asset &person, const Things &things, const assets::Asset &effects) {
	Scenery out;
	const auto into = [&](Drawable &place, const assets::Asset &asset) -> std::expected<void, render::Error> {
		auto made = Drawable::make(renderer, asset, true);
		if (!made) {
			return std::unexpected(made.error());
		}
		place = std::move(*made);
		return {};
	};
	for (const auto &[place, asset] : {std::pair{&out.level_, &level}, {&out.character_, &person}, {&out.effects_, &effects}}) {
		if (auto done = into(*place, *asset); !done) {
			return std::unexpected(done.error());
		}
	}
	for (const auto &[key, thing] : things) {
		if (auto done = into(out.people_[key], *thing); !done) {
			return std::unexpected(done.error());
		}
	}
	if (!level.model.indices.empty()) {
		auto geometry = renderer.makeGeometry(out.level_.vertices, level.model.indices);
		if (!geometry) {
			return std::unexpected(geometry.error());
		}
		out.geometry_ = std::move(*geometry);
	}
	for (const convert::Model::Batch &batch : level.model.batches) {
		render::Box &box = out.boxes_.emplace_back();
		for (const std::uint32_t vertex : std::span(level.model.indices).subspan(batch.first, batch.count)) {
			box.add(level.model.vertices[vertex].position);
		}
	}
	return out;
}

void Scenery::addBatch(const render::Batch &batch) {
	if (!batches_.empty()) {
		render::Batch &last = batches_.back();
		if (last.geometry == batch.geometry && last.first + last.count == batch.first && last.material == batch.material) {
			last.count += batch.count;
			return;
		}
	}
	batches_.push_back(batch);
}

void Scenery::addLevel(const assets::Asset &asset, std::size_t from, std::size_t to, const std::set<std::uint32_t> &gone, std::span<const sim::Ground::Turn> turns, const render::Frustum &frustum) {
	for (std::size_t i = from; i < to; ++i) {
		const std::size_t source = level_.source[i];
		const convert::Model::Batch &of = asset.model.batches[source];
		if (!gone.empty() && gone.contains(of.below)) {
			continue;
		}
		render::Batch batch = level_.batches[i];
		// The last of them counts.
		const sim::Ground::Turn *turn = nullptr;
		for (const sim::Ground::Turn &one : turns) {
			turn = one.node == of.below ? &one : turn;
		}
		if (turn != nullptr) {
			// What has turned is sent as it is now.
			batch.first = static_cast<std::uint32_t>(indices_.size());
			for (const std::uint32_t index : std::span(asset.model.indices).subspan(of.first, of.count)) {
				render::Vertex vertex = level_.vertices[index];
				vertex.position = sim::Ground::turned(*turn, vertex.position);
				indices_.push_back(static_cast<std::uint32_t>(vertices_.size()));
				vertices_.push_back(vertex);
			}
		} else if (!frustum.sees(boxes_[source])) {
			continue;
		} else {
			batch.geometry = &*geometry_;
		}
		addBatch(batch);
	}
}

void Scenery::addModel(const convert::Model &model, const std::vector<render::Batch> &batches) {
	const auto base = static_cast<std::uint32_t>(vertices_.size()), first = static_cast<std::uint32_t>(indices_.size());
	for (const convert::Model::Vertex &v : model.vertices) {
		vertices_.push_back({v.position, v.color, v.uv});
	}
	for (const std::uint32_t index : model.indices) {
		indices_.push_back(base + index);
	}
	for (render::Batch batch : batches) {
		batch.first += first;
		addBatch(batch);
	}
}

void Scenery::update(const assets::Asset &asset, const convert::Model &person, std::span<const Crowd::Shown> others, const std::set<std::uint32_t> &gone, std::span<const sim::Ground::Turn> turns, bool shown, const render::Matrix &seen, float seconds) {
	vertices_.clear();
	indices_.clear();
	batches_.clear();
	level_.sort(asset, eyeOf(seen));
	level_.scroll(asset, seconds);
	const render::Frustum frustum(seen);
	// Before what is drawn at the end of a frame.
	addLevel(asset, 0, level_.late, gone, turns, frustum);
	if (shown) {
		addModel(person, character_.batches);
	}
	for (const Crowd::Shown &other : others) {
		if (const auto found = people_.find(other.type); found != people_.end()) {
			addModel(other.model, found->second.batches);
		}
	}
	addLevel(asset, level_.late, level_.batches.size(), gone, turns, frustum);
}

void Scenery::add(const Effects::Shown &shown, const assets::Asset &asset) {
	const auto base = static_cast<std::uint32_t>(vertices_.size()), first = static_cast<std::uint32_t>(indices_.size());
	vertices_.insert(vertices_.end(), shown.vertices.begin(), shown.vertices.end());
	for (const std::uint32_t index : shown.indices) {
		indices_.push_back(base + index);
	}
	for (const auto &run : shown.runs) {
		const auto texture = effects_.textures.find(run.texture);
		if (texture == effects_.textures.end()) {
			continue;
		}
		render::Material material{};
		material.texture = &texture->second;
		material.blend = blendOf(asset.textures.at(run.texture).blend);
		material.writeDepth = false;
		material.fogged = material.blend == render::Blend::Mix;
		material.discardClear = true;
		batches_.push_back({first + run.first, run.count, material});
	}
}

void Scenery::cover(const Flat &flat) {
	const auto base = static_cast<std::uint32_t>(vertices_.size()), first = static_cast<std::uint32_t>(indices_.size());
	vertices_.insert(vertices_.end(), flat.vertices.begin(), flat.vertices.end());
	for (const std::uint32_t index : flat.indices) {
		indices_.push_back(base + index);
	}
	render::Material material{};
	material.blend = render::Blend::Mix;
	material.writeDepth = false;
	material.flat = true;
	batches_.push_back({first, static_cast<std::uint32_t>(flat.indices.size()), material});
}

}  // namespace socom::apps
