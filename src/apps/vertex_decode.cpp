// Parses a mesh from a file and prints every vertex, for tools/harness/compare_vertices.py.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "formats/mesh.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: vertex_decode MESH\n");
		return 1;
	}
	std::ifstream in(argv[1], std::ios::binary);
	const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
	const auto object = std::as_bytes(std::span(bytes));
	const auto mesh = formats::parseMesh(object);
	if (!mesh) {
		std::fprintf(stderr, "%s\n", mesh.error().message.c_str());
		return 1;
	}
	for (const formats::DrawList &list : mesh->lists) {
		for (std::size_t i = 0; i < list.count; ++i) {
			const formats::MeshVertex v = vertex(object, list, i);
			const auto color = v.color.value_or(std::array<std::uint8_t, 4>{});
			std::printf("%.9g %.9g %.9g %.9g %.9g %u %u %u %u\n", v.position[0], v.position[1], v.position[2], v.uv[0], v.uv[1],
						color[0], color[1], color[2], color[3]);
		}
	}
	return 0;
}
