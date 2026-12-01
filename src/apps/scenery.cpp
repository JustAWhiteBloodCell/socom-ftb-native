#include "scenery.h"

#include "convert/lighting.h"

namespace socom::apps {

std::expected<Scenery, render::Error> Scenery::make(render::Renderer &renderer, const assets::Asset &level, const assets::Asset &person, const Things &things, const assets::Asset &effects) {
	Scenery out;
	for (const auto &[place, asset] : {std::pair{&out.level_, &level}, {&out.effects_, &effects}}) {
		auto made = Drawable::make(renderer, *asset, true);
		if (!made) {
			return std::unexpected(made.error());
		}
		*place = std::move(*made);
	}
	auto character = makeBody(renderer, person);
	if (!character) {
		return std::unexpected(character.error());
	}
	out.character_ = std::move(*character);
	for (const auto &[key, thing] : things) {
		auto made = makeBody(renderer, *thing);
		if (!made) {
			return std::unexpected(made.error());
		}
		out.people_.emplace(key, std::move(*made));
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

std::expected<Scenery::Body, render::Error> Scenery::makeBody(render::Renderer &renderer, const assets::Asset &asset) {
	Body out;
	auto drawable = Drawable::make(renderer, asset, true);
	const auto vertices = assets::unposed(asset);
	if (!drawable || !vertices) {
		return std::unexpected(drawable ? render::Error{vertices.error().message} : drawable.error());
	}
	out.drawable = std::move(*drawable);
	if (asset.model.indices.empty() || asset.pieces.empty()) {
		return out;
	}
	if (vertices->size() != asset.model.vertices.size()) {
		return std::unexpected(render::Error{"a model that is not its pieces"});
	}
	std::vector<render::BodyVertex> bodies;
	bodies.reserve(vertices->size());
	for (const convert::Unposed &v : *vertices) {
		bodies.push_back({v.position, v.color, v.uv, v.normal, v.lit ? 1.0f : 0.0f, v.weights, v.bones});
	}
	auto geometry = renderer.makeGeometry(bodies, asset.model.indices);
	if (!geometry) {
		return std::unexpected(geometry.error());
	}
	out.geometry = std::move(*geometry);
	if (asset.universe) {
		const convert::LightTerms terms = convert::lightTerms(*asset.universe, convert::kLitMaterial, 1);
		const auto row = [](const auto &v) { return render::Row{static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2]), 0}; };
		out.head[1] = row(terms.ambient);
		for (std::size_t n = 0; n < terms.lights.size(); ++n) {
			out.head[2 + 2 * n] = row(terms.lights[n].direction);
			out.head[3 + 2 * n] = row(terms.lights[n].color);
		}
	}
	return out;
}

void Scenery::addBatch(const render::Batch &batch) {
	if (!batches_.empty()) {
		render::Batch &last = batches_.back();
		if (last.geometry == batch.geometry && last.first + last.count == batch.first && last.body == batch.body && last.material == batch.material) {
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
		// The last of them counts.
		const sim::Ground::Turn *turn = nullptr;
		for (const sim::Ground::Turn &one : turns) {
			turn = one.node == of.below ? &one : turn;
		}
		if (turn != nullptr) {
			// What has turned is sent as it is now.
			render::Batch batch = level_.batches[i];
			batch.first = static_cast<std::uint32_t>(indices_.size());
			for (const std::uint32_t index : std::span(asset.model.indices).subspan(of.first, of.count)) {
				render::Vertex vertex = level_.vertices[index];
				vertex.position = sim::Ground::turned(*turn, vertex.position);
				indices_.push_back(static_cast<std::uint32_t>(vertices_.size()));
				vertices_.push_back(vertex);
			}
			addBatch(batch);
		} else if (frustum.sees(boxes_[source])) {
			render::Batch batch = level_.batches[i];
			batch.geometry = &*geometry_;
			addBatch(batch);
		}
	}
}

void Scenery::addBody(const Character::Posed &posed, const Body &body, const render::Frustum &frustum) {
	// More than any pose reaches, with what is held.
	constexpr float kReach = 40;
	const auto &[x, y, z] = posed.at;
	if (!body.geometry || !frustum.sees({{x - kReach, y - kReach, z - kReach}, {x + kReach, y + kReach, z + kReach}})) {
		return;
	}
	const auto first = static_cast<std::uint32_t>(rows_.size());
	rows_.insert(rows_.end(), body.head.begin(), body.head.end());
	rows_[first] = {x, y, z, 0};
	for (const convert::Matrix &m : posed.palette) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			rows_.push_back({m[axis], m[4 + axis], m[8 + axis], m[12 + axis]});
		}
	}
	for (render::Batch batch : body.drawable.batches) {
		batch.geometry = &*body.geometry;
		batch.body = first;
		addBatch(batch);
	}
}

void Scenery::update(const assets::Asset &asset, const Character::Posed &person, std::span<const Crowd::Shown> others, const std::set<std::uint32_t> &gone, std::span<const sim::Ground::Turn> turns, bool shown, const render::Matrix &seen, float seconds) {
	vertices_.clear();
	indices_.clear();
	batches_.clear();
	rows_.clear();
	level_.sort(asset, eyeOf(seen));
	level_.scroll(asset, seconds);
	const render::Frustum frustum(seen);
	// Before what is drawn at the end of a frame.
	addLevel(asset, 0, level_.late, gone, turns, frustum);
	if (shown) {
		addBody(person, character_, frustum);
	}
	for (const Crowd::Shown &other : others) {
		if (const auto found = people_.find(other.type); found != people_.end()) {
			addBody(other.posed, found->second, frustum);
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
