#include "platform/window.h"

#include "platform/presenter.h"

namespace socom::platform {

std::unexpected<Error> sdlError(const char *what) { return std::unexpected(Error{std::string(what) + " failed: " + SDL_GetError()}); }

std::expected<std::unique_ptr<Window>, Error> Window::create(const char *title, Extent size, bool fullscreen) {
	const auto api = render::choose();
	if (!api) {
		return std::unexpected(api.error());
	}
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
		return sdlError("SDL_InitSubSystem");
	}
	std::unique_ptr<Window> window(new Window());
#if SOCOM_OPENGL
	auto presenter = *api == render::Api::OpenGl ? makeGlPresenter(title, size, fullscreen) : makeVulkanPresenter(title, size, fullscreen);
#else
	auto presenter = makeVulkanPresenter(title, size, fullscreen);
#endif
	if (!presenter) {
		return std::unexpected(presenter.error());
	}
	window->presenter_ = std::move(*presenter);
	return window;
}

Window::Window() = default;

Window::~Window() {
	presenter_.reset();
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

const render::Device &Window::device() const { return presenter_->device(); }

std::expected<void, Error> Window::present(render::Renderer &renderer, const render::Scene &scene) { return presenter_->present(renderer, scene); }

}  // namespace socom::platform
