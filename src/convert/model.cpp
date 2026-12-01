#include "convert/model.h"

#include "convert/lighting.h"

namespace socom::convert {

namespace {

// The PSP's numbers.
constexpr unsigned kTriangles = 3, kStrip = 4, kFan = 5;

// Moves a vertex by its bones, as the PSP does: the weights are not made to add up to 1.
void skin(formats::MeshVertex &v, const formats::DrawList &list, std::span<const Matrix> bones) {
	if (list.bones.empty()) {
		return;
	}
	const auto position = v.position;
	const auto normal = v.normal.value_or(std::array<float, 3>{});
	std::array<float, 3> moved{}, turned{};
	for (std::size_t i = 0; i < list.bones.size(); ++i) {
		const Matrix &m = list.bones[i] < bones.size() ? bones[list.bones[i]] : formats::node::kIdentity;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			const float part = normal[0] * m[axis] + normal[1] * m[4 + axis] + normal[2] * m[8 + axis];
			turned[axis] += v.weights[i] * part;
			moved[axis] += v.weights[i] * (position[0] * m[axis] + position[1] * m[4 + axis] + position[2] * m[8 + axis] + m[12 + axis]);
		}
	}
	v.position = moved;
	if (v.normal) {
		v.normal = turned;
	}
}

void move(formats::MeshVertex &v, const Matrix &m) {
	const auto position = v.position;
	const auto normal = v.normal.value_or(std::array<float, 3>{});
	std::array<float, 3> turned{};
	for (std::size_t axis = 0; axis < 3; ++axis) {
		turned[axis] = normal[0] * m[axis] + normal[1] * m[4 + axis] + normal[2] * m[8 + axis];
		v.position[axis] = position[0] * m[axis] + position[1] * m[4 + axis] + position[2] * m[8 + axis] + m[12 + axis];
	}
	if (v.normal) {
		v.normal = turned;
	}
}

// Adds the triangles of one draw, whose first vertex is at base.
void appendDraw(std::vector<std::uint32_t> &indices, const formats::Draw &draw, std::uint32_t base) {
	const std::uint32_t triangles = draw.primitive == kTriangles ? draw.count / 3u : draw.count < 3 ? 0 : draw.count - 2u;
	for (std::uint32_t t = 0; t < triangles; ++t) {
		if (draw.primitive == kTriangles) {
			indices.insert(indices.end(), {base + 3 * t, base + 3 * t + 1, base + 3 * t + 2});
		} else if (draw.primitive == kFan) {
			indices.insert(indices.end(), {base, base + t + 1, base + t + 2});
		} else {
			// Every second triangle of a strip is the other way round.
			indices.insert(indices.end(), {base + t + t % 2, base + t + 1 - t % 2, base + t + 2});
		}
	}
}

bool isLit(const formats::DrawList &list, const formats::MeshVertex &v) { return v.normal && (list.format.weights != 0 || !v.color); }

std::array<float, 2> uvOf(const formats::MeshVertex &v, const formats::Material &material) {
	return {v.uv[0] * material.uvScale[0] + material.uvOffset[0], v.uv[1] * material.uvScale[1] + material.uvOffset[1]};
}

}  // namespace

void appendUnposed(std::vector<Unposed> &vertices, std::span<const std::byte> object, const formats::Mesh &mesh, bool lit, std::optional<std::uint16_t> bones, std::uint16_t place) {
	for (std::size_t i = 0; i < mesh.lists.size(); ++i) {
		const formats::DrawList &list = mesh.lists[i];
		const formats::Material &material = mesh.materials[i];
		for (std::size_t v = 0; v < list.count; ++v) {
			const formats::MeshVertex in = vertex(object, list, v);
			Unposed out{in.position, in.color.value_or(material.color), uvOf(in, material), in.normal.value_or(std::array<float, 3>{}), lit && isLit(list, in), {}, {}};
			if (list.bones.empty()) {
				out.weights[0] = 1;
				out.bones[0] = place;
			} else if (!bones) {
				out.weights[0] = 1;
			} else {
				for (std::size_t k = 0; k < list.bones.size(); ++k) {
					out.weights[k] = in.weights[k];
					out.bones[k] = static_cast<std::uint16_t>(*bones + list.bones[k]);
				}
			}
			vertices.push_back(out);
		}
	}
}

void append(Model &model, std::span<const std::byte> object, const formats::Mesh &mesh, const formats::Universe *universe,
			std::span<const Matrix> bones, const Matrix *place) {
	for (std::size_t i = 0; i < mesh.lists.size(); ++i) {
		const formats::DrawList &list = mesh.lists[i];
		const formats::Material &material = mesh.materials[i];
		const auto base = static_cast<std::uint32_t>(model.vertices.size());
		const auto first = static_cast<std::uint32_t>(model.indices.size());
		for (std::size_t v = 0; v < list.count; ++v) {
			formats::MeshVertex in = vertex(object, list, v);
			if (!bones.empty()) {
				skin(in, list, bones);
			}
			if (place != nullptr && list.bones.empty()) {
				move(in, *place);
			}
			Model::Vertex out{in.position, material.color, {}};
			if (universe != nullptr && isLit(list, in)) {
				const auto lit = light(*universe, *in.normal, kLitMaterial, 1);
				out.color = {lit[0], lit[1], lit[2], 255};
			} else if (in.color) {
				out.color = *in.color;
			}
			out.uv = uvOf(in, material);
			model.vertices.push_back(out);
		}
		std::uint32_t at = base;
		for (const formats::Draw &draw : list.draws) {
			if (draw.primitive == kTriangles || draw.primitive == kStrip || draw.primitive == kFan) {
				appendDraw(model.indices, draw, at);
			} else {
				++model.otherPrimitives;
			}
			at += draw.count;
		}
		const auto count = static_cast<std::uint32_t>(model.indices.size()) - first;
		if (count != 0) {
			model.batches.push_back({first, count, material});
		}
	}
}

void append(Model &model, std::span<const std::byte> object, const formats::Mesh &mesh, const formats::Placement &placement) {
	const std::size_t first = model.vertices.size(), batches = model.batches.size();
	append(model, object, mesh);
	for (std::size_t i = batches; i < model.batches.size(); ++i) {
		model.batches[i].cut = placement.cut;
	}
	const auto &m = placement.matrix;
	for (std::size_t i = first; i < model.vertices.size(); ++i) {
		Model::Vertex &v = model.vertices[i];
		const auto p = v.position;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			v.position[axis] = p[0] * m[axis] + p[1] * m[4 + axis] + p[2] * m[8 + axis] + m[12 + axis];
		}
		// Alpha is the material's alone.
		for (std::size_t channel = 0; channel < 3; ++channel) {
			v.color[channel] = static_cast<std::uint8_t>(v.color[channel] * placement.color[channel] / 255);
		}
	}
}

}  // namespace socom::convert
