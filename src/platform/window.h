#pragma once

#include <SDL3/SDL.h>

#include "render/renderer.h"

namespace socom::platform {

using render::Error;
using render::Extent;

// An SDL3 window that shows a renderer's picture, letterboxed. The only place SDL is used.
class Window {
public:
	[[nodiscard]] static std::expected<std::unique_ptr<Window>, Error> create(const char *title, Extent size);
	Window(const Window &) = delete;
	Window &operator=(const Window &) = delete;
	~Window();

	const render::Device &device() const { return *device_; }

	// Draws the scene and shows it. A frame that cannot be shown (minimized, resizing) is skipped.
	[[nodiscard]] std::expected<void, Error> present(render::Renderer &renderer, const render::Scene &scene);

private:
	Window() = default;
	[[nodiscard]] std::expected<void, Error> makeSwapchain();

	SDL_Window *window_ = nullptr;
	std::unique_ptr<render::Device> device_;
	VkSurfaceKHR surface_ = VK_NULL_HANDLE;
	render::SwapchainHandle swapchain_;
	std::vector<VkImage> images_;
	std::vector<render::SemaphoreHandle> rendered_;  // one per image
	Extent extent_;
	render::SemaphoreHandle acquired_;
	render::FenceHandle fence_;
	render::PoolHandle pool_;
	VkCommandBuffer commands_ = VK_NULL_HANDLE;
};

// The largest centered rectangle with the PSP's shape that fits in outer.
struct Rect {
	std::int32_t x, y, width, height;
	bool operator==(const Rect &) const = default;
};
[[nodiscard]] Rect letterbox(Extent outer);

}  // namespace socom::platform
