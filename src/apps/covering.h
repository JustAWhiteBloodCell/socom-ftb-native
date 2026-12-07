#pragma once

#include <cstdint>
#include <vector>

#include "render/renderer.h"

namespace socom::apps {

// What is drawn over a mission's picture: a game's HUD.
class Covering {
public:
	virtual ~Covering() = default;
	// Adds it to a picture, after all else.
	virtual void draw(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices, std::vector<render::Batch> &batches) = 0;
};

}  // namespace socom::apps
