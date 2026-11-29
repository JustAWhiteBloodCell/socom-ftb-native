#pragma once

#include <array>
#include <cstdint>

#include "formats/universe.h"

namespace socom::convert {

// What the PSP's lighting makes of a vertex: ambient light times the material, plus each light's color times the
// brightness for how much the normal faces it. The normal need not be of length 1. Red, green, blue.
[[nodiscard]] std::array<std::uint8_t, 3> light(const formats::Universe &universe, const std::array<float, 3> &normal,
												const std::array<std::uint8_t, 4> &material, float brightness);

}  // namespace socom::convert
