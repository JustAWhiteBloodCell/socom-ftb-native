#include "platform/presenter.h"
#include "render/gl.h"
#include "render/phases.h"

namespace socom::platform {

namespace {

class GlPresenter final : public Presenter {
public:
	GlPresenter() = default;
	~GlPresenter() override;
	[[nodiscard]] std::expected<void, Error> open(const char *title, Extent size, bool fullscreen);

	const render::Device &device() const override { return *device_; }
	[[nodiscard]] std::expected<void, Error> present(render::Renderer &renderer, const render::Scene &scene) override;

private:
	SDL_Window *window_ = nullptr;
	std::unique_ptr<render::GlDevice> device_;
	Uint64 next_ = 0;  // when the next picture is due
};

std::expected<void, Error> GlPresenter::open(const char *title, Extent size, bool fullscreen) {
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	// The picture is drawn elsewhere and only copied to the window.
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
	window_ = SDL_CreateWindow(title, static_cast<int>(size.width), static_cast<int>(size.height),
							   SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
	if (window_ == nullptr) {
		return sdlError("SDL_CreateWindow");
	}
	const SDL_GLContext context = SDL_GL_CreateContext(window_);
	if (context == nullptr) {
		return sdlError("SDL_GL_CreateContext");
	}
	auto device = render::GlDevice::make({[window = window_, context] { return SDL_GL_MakeCurrent(window, context); }, [context] { SDL_GL_DestroyContext(context); },
										  [](const char *name) { return reinterpret_cast<void *>(SDL_GL_GetProcAddress(name)); }});
	if (!device) {
		return std::unexpected(device.error());
	}
	device_ = std::move(*device);
	// As the display shows pictures. A driver that cannot wait for it only shows more of them.
	SDL_GL_SetSwapInterval(1);
	return {};
}

GlPresenter::~GlPresenter() {
	device_.reset();
	if (window_ != nullptr) {
		SDL_DestroyWindow(window_);
	}
}

std::expected<void, Error> GlPresenter::present(render::Renderer &renderer, const render::Scene &scene) {
	int width = 0, height = 0;
	SDL_GetWindowSizeInPixels(window_, &width, &height);
	if (width <= 0 || height <= 0 || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0) {
		return {};
	}
	auto &backend = static_cast<render::GlRenderer &>(renderer.backend());
	if (auto done = backend.draw(scene); !done) {
		return done;
	}
	const render::GlFunctions &gl = device_->gl();
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, backend.framebuffer());
	gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	gl.Viewport(0, 0, width, height);
	const std::array<float, 4> black{0, 0, 0, 1};
	gl.ClearBufferfv(GL_COLOR, 0, black.data());
	const Rect box = letterbox({static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)});
	// Rows of a window go upwards.
	gl.BlitFramebuffer(0, 0, static_cast<GLint>(renderer.extent().width), static_cast<GLint>(renderer.extent().height), box.x, height - box.y, box.x + box.width,
					   height - box.y - box.height, GL_COLOR_BUFFER_BIT, renderer.settings().smoothUpscale ? GL_LINEAR : GL_NEAREST);
	if (!SDL_GL_SwapWindow(window_)) {
		return sdlError("SDL_GL_SwapWindow");
	}
	render::lap(scene.phases, "present");
	// Some drivers, as that of a virtual machine, do not wait for the display. No more pictures than it can show.
	const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
	if (mode != nullptr && mode->refresh_rate > 1) {
		const Uint64 now = SDL_GetTicksNS();
		if (now < next_) {
			SDL_DelayPrecise(next_ - now);
		}
		// Late by a whole picture, it does not hurry after.
		const auto each = static_cast<Uint64>(1e9f / mode->refresh_rate);
		next_ = now > next_ + each ? now + each : next_ + each;
	}
	render::lap(scene.phases, "pace");
	return {};
}

}  // namespace

std::expected<std::unique_ptr<Presenter>, Error> makeGlPresenter(const char *title, Extent size, bool fullscreen) {
	auto presenter = std::make_unique<GlPresenter>();
	if (auto done = presenter->open(title, size, fullscreen); !done) {
		return std::unexpected(done.error());
	}
	return presenter;
}

}  // namespace socom::platform
