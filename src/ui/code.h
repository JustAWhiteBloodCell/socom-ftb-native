#pragma once

#include "ui/player.h"

namespace socom::ui {

// Where code runs and what it can reach.
struct CodeContext {
	const formats::Movie &movie;
	const formats::Texts *texts;
	PlayerState &state;
	Host &host;
	std::vector<Instance *> path;  // from the root to the timeline it belongs to
};

// Runs the code of a frame or a handler. What cannot be done is counted in the state's problems and ends it.
void run(CodeContext &context, std::span<const std::byte> code);

// The timeline of an instance. The root's is the main one.
[[nodiscard]] const formats::Timeline &timelineOf(const formats::Movie &movie, const Instance &instance, bool root);

// The variable's name without what says that it is the movie's: "_level0:", "/:".
[[nodiscard]] std::string_view plainName(std::string_view name);

}  // namespace socom::ui
