#pragma once

#include <map>
#include <string>

#include "formats/texts.h"
#include "ui/text.h"

namespace socom::ui {

using formats::Error;

struct ClipState {
	std::uint16_t frame = 0;
	std::uint16_t alpha = 256;  // as code sets it, on top of the key's. 256 is 1
};

// What a movie shows at one moment, given from outside: there is no player yet.
struct Still {
	std::uint16_t frame = 0;  // of the main timeline
	// Clips and buttons that are not at their first frame, by the depths that lead to them, as "3/1".
	std::map<std::string, ClipState> clips;
	std::map<std::string, std::string> values;  // of variables
};

struct Vertex {
	float x = 0, y = 0;  // on the stage, in units of 1/20 pixel
	float u = 0, v = 0;
};

// Triangles of one color, blended by their alpha.
struct Draw {
	std::optional<std::uint32_t> texture;  // of the library
	formats::Color color{};
	std::vector<Vertex> vertices;
};

// In drawing order. texts may be null: then texts that a movie names by hash stay empty.
[[nodiscard]] std::expected<std::vector<Draw>, Error> drawStill(const formats::MovieLibrary &library, const formats::Movie &movie,
															   const formats::Texts *texts, const Still &still);

}  // namespace socom::ui
