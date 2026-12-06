#pragma once

#include "formats/mesh.h"

namespace socom::formats {

// State blocks of 0x180 bytes, each with its draw and vertex format, the vertices after all of them: Fireteam Bravo 1's layout,
// as docs/re/ftb1.md has it.
class Mesh180 final : public MeshReader {
public:
	[[nodiscard]] std::expected<Mesh, Error> read(std::span<const std::byte> object) const override { return parseMesh180(object); }
	[[nodiscard]] std::string_view layout() const override { return "mesh-180"; }
};

}  // namespace socom::formats
