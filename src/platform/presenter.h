#pragma once

#include <SDL3/SDL.h>

#include "platform/window.h"

namespace socom::platform {

// An SDL window with one graphics interface.
class Presenter {
public:
	Presenter() = default;
	Presenter(const Presenter &) = delete;
	Presenter &operator=(const Presenter &) = delete;
	virtual ~Presenter() = default;
	virtual const render::Device &device() const = 0;
	// The renderer is one that was made for device().
	[[nodiscard]] virtual std::expected<void, Error> present(render::Renderer &renderer, const render::Scene &scene) = 0;
};

[[nodiscard]] std::expected<std::unique_ptr<Presenter>, Error> makeVulkanPresenter(const char *title, Extent size, bool fullscreen);
[[nodiscard]] std::expected<std::unique_ptr<Presenter>, Error> makeGlPresenter(const char *title, Extent size, bool fullscreen);

[[nodiscard]] std::unexpected<Error> sdlError(const char *what);

}  // namespace socom::platform
