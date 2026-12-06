#pragma once

#include "formats/mesh.h"

namespace socom::formats {

// State blocks of 0x140 bytes: Fireteam Bravo 2's layout, as docs/re/meshes.md has it.
class Mesh140 final : public MeshReader {
public:
	[[nodiscard]] std::expected<Mesh, Error> read(std::span<const std::byte> object) const override { return parseMesh(object); }
	[[nodiscard]] std::string_view layout() const override { return "mesh-140"; }
};

}  // namespace socom::formats
