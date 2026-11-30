#pragma once

#include <SDL3/SDL.h>

#include "render/renderer.h"

namespace socom::platform {

using render::Error;
using render::Extent;

class Presenter;

// An SDL3 window that shows a renderer's picture, letterboxed. The only place SDL is used.
class Window {
public:
	// With the graphics interface that render::choose picks.
	[[nodiscard]] static std::expected<std::unique_ptr<Window>, Error> create(const char *title, Extent size, bool fullscreen = false);
	Window(const Window &) = delete;
	Window &operator=(const Window &) = delete;
	~Window();

	const render::Device &device() const;

	// Draws the scene and shows it. A frame that cannot be shown (minimized, resizing) is skipped.
	[[nodiscard]] std::expected<void, Error> present(render::Renderer &renderer, const render::Scene &scene);

private:
	Window();
	std::unique_ptr<Presenter> presenter_;
};

// The largest centered rectangle with the PSP's shape that fits in outer.
struct Rect {
	std::int32_t x, y, width, height;
	bool operator==(const Rect &) const = default;
};
[[nodiscard]] Rect letterbox(Extent outer);

}  // namespace socom::platform
