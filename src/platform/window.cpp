#include "platform/window.h"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>

namespace socom::platform {

namespace {

std::unexpected<Error> sdlError(const char *what) {
	return std::unexpected(Error{std::string(what) + " failed: " + SDL_GetError()});
}

}  // namespace

std::expected<std::unique_ptr<Window>, Error> Window::create(const char *title, Extent size) {
	std::unique_ptr<Window> window(new Window());
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
		return sdlError("SDL_InitSubSystem");
	}
	window->window_ = SDL_CreateWindow(title, static_cast<int>(size.width), static_cast<int>(size.height),
									   SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (window->window_ == nullptr) {
		return sdlError("SDL_CreateWindow");
	}
	Uint32 count = 0;
	const char *const *extensions = SDL_Vulkan_GetInstanceExtensions(&count);
	if (extensions == nullptr) {
		return sdlError("SDL_Vulkan_GetInstanceExtensions");
	}
	auto device = render::Device::create({.instanceExtensions = {extensions, extensions + count}});
	if (!device) {
		return std::unexpected(device.error());
	}
	window->device_ = std::move(*device);
	const VkDevice vk = window->device_->get();
	if (!SDL_Vulkan_CreateSurface(window->window_, window->device_->instance(), nullptr, &window->surface_)) {
		return sdlError("SDL_Vulkan_CreateSurface");
	}
	VkBool32 supported = VK_FALSE;
	vkGetPhysicalDeviceSurfaceSupportKHR(window->device_->physical(), window->device_->family(), window->surface_, &supported);
	if (supported != VK_TRUE) {
		return std::unexpected(Error{"the graphics queue cannot present to this window"});
	}

	VkSemaphoreCreateInfo semaphoreInfo{};
	semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
	VkSemaphore semaphore = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateSemaphore(vk, &semaphoreInfo, nullptr, &semaphore); r != VK_SUCCESS) {
		return render::failed("vkCreateSemaphore", r);
	}
	window->acquired_ = render::SemaphoreHandle(vk, semaphore);
	VkFenceCreateInfo fenceInfo{};
	fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	VkFence fence = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateFence(vk, &fenceInfo, nullptr, &fence); r != VK_SUCCESS) {
		return render::failed("vkCreateFence", r);
	}
	window->fence_ = render::FenceHandle(vk, fence);
	VkCommandPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	poolInfo.queueFamilyIndex = window->device_->family();
	VkCommandPool pool = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateCommandPool(vk, &poolInfo, nullptr, &pool); r != VK_SUCCESS) {
		return render::failed("vkCreateCommandPool", r);
	}
	window->pool_ = render::PoolHandle(vk, pool);
	VkCommandBufferAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = pool;
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	if (const VkResult r = vkAllocateCommandBuffers(vk, &allocate, &window->commands_); r != VK_SUCCESS) {
		return render::failed("vkAllocateCommandBuffers", r);
	}
	return window;
}

Window::~Window() {
	if (device_) {
		vkDeviceWaitIdle(device_->get());
	}
	// In reverse order of creation, all before the device and the surface they need.
	pool_.reset();
	fence_.reset();
	acquired_.reset();
	rendered_.clear();
	swapchain_.reset();
	if (surface_ != VK_NULL_HANDLE) {
		vkDestroySurfaceKHR(device_->instance(), surface_, nullptr);
	}
	device_.reset();
	if (window_ != nullptr) {
		SDL_DestroyWindow(window_);
	}
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

std::expected<void, Error> Window::makeSwapchain() {
	const VkDevice vk = device_->get();
	vkDeviceWaitIdle(vk);
	VkSurfaceCapabilitiesKHR caps{};
	if (const VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_->physical(), surface_, &caps); r != VK_SUCCESS) {
		return render::failed("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", r);
	}
	Extent extent{caps.currentExtent.width, caps.currentExtent.height};
	if (extent.width == UINT32_MAX) {
		// Wayland: the window's size is ours to choose.
		int width = 0, height = 0;
		SDL_GetWindowSizeInPixels(window_, &width, &height);
		extent = {std::clamp(static_cast<std::uint32_t>(width), caps.minImageExtent.width, caps.maxImageExtent.width),
				  std::clamp(static_cast<std::uint32_t>(height), caps.minImageExtent.height, caps.maxImageExtent.height)};
	}
	rendered_.clear();
	images_.clear();
	swapchain_.reset();
	extent_ = extent;
	if (extent.width == 0 || extent.height == 0) {
		return {};  // Minimized.
	}
	std::uint32_t count = 0;
	vkGetPhysicalDeviceSurfaceFormatsKHR(device_->physical(), surface_, &count, nullptr);
	std::vector<VkSurfaceFormatKHR> formats(count);
	vkGetPhysicalDeviceSurfaceFormatsKHR(device_->physical(), surface_, &count, formats.data());
	// UNORM, so that the blit copies values and does not convert them.
	const auto format = std::ranges::find_if(formats, [](const VkSurfaceFormatKHR &f) {
		return f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM;
	});
	if (format == formats.end() || (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0) {
		return std::unexpected(Error{"the window offers no format that can be blitted to"});
	}
	VkSwapchainCreateInfoKHR info{};
	info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
	info.surface = surface_;
	info.minImageCount = std::max(caps.minImageCount, 2u);
	info.imageFormat = format->format;
	info.imageColorSpace = format->colorSpace;
	info.imageExtent = {extent.width, extent.height};
	info.imageArrayLayers = 1;
	info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	info.preTransform = caps.currentTransform;
	info.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) != 0
							  ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
							  : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
	info.presentMode = VK_PRESENT_MODE_FIFO_KHR;  // Always there.
	info.clipped = VK_TRUE;
	VkSwapchainKHR swapchain = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateSwapchainKHR(vk, &info, nullptr, &swapchain); r != VK_SUCCESS) {
		return render::failed("vkCreateSwapchainKHR", r);
	}
	swapchain_ = render::SwapchainHandle(vk, swapchain);
	vkGetSwapchainImagesKHR(vk, swapchain, &count, nullptr);
	images_.resize(count);
	vkGetSwapchainImagesKHR(vk, swapchain, &count, images_.data());
	for (std::uint32_t i = 0; i < count; ++i) {
		VkSemaphoreCreateInfo semaphoreInfo{};
		semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		VkSemaphore semaphore = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateSemaphore(vk, &semaphoreInfo, nullptr, &semaphore); r != VK_SUCCESS) {
			return render::failed("vkCreateSemaphore", r);
		}
		rendered_.emplace_back(vk, semaphore);
	}
	return {};
}

std::expected<void, Error> Window::present(render::Renderer &renderer, const render::Scene &scene) {
	const VkDevice vk = device_->get();
	int width = 0, height = 0;
	SDL_GetWindowSizeInPixels(window_, &width, &height);
	if (width <= 0 || height <= 0 || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0) {
		return {};
	}
	if (!swapchain_ || extent_ != Extent{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}) {
		if (auto done = makeSwapchain(); !done) {
			return done;
		}
		if (!swapchain_) {
			return {};
		}
	}
	std::uint32_t index = 0;
	const VkResult acquired = vkAcquireNextImageKHR(vk, swapchain_.get(), UINT64_MAX, acquired_.get(), VK_NULL_HANDLE, &index);
	if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
		swapchain_.reset();
		return {};
	}
	if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
		return render::failed("vkAcquireNextImageKHR", acquired);
	}
	VkCommandBufferBeginInfo begin{};
	begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (const VkResult r = vkBeginCommandBuffer(commands_, &begin); r != VK_SUCCESS) {
		return render::failed("vkBeginCommandBuffer", r);
	}
	if (auto done = renderer.record(commands_, scene); !done) {
		return done;
	}
	const VkImage target = images_[index];
	render::transition(commands_, target, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	const VkClearColorValue black{};
	const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
	vkCmdClearColorImage(commands_, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
	render::transition(commands_, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	const Rect box = letterbox(extent_);
	VkImageBlit blit{};
	blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	blit.srcOffsets[1] = {static_cast<std::int32_t>(renderer.extent().width), static_cast<std::int32_t>(renderer.extent().height), 1};
	blit.dstOffsets[0] = {box.x, box.y, 0};
	blit.dstOffsets[1] = {box.x + box.width, box.y + box.height, 1};
	vkCmdBlitImage(commands_, renderer.image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target,
				   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
				   renderer.settings().smoothUpscale ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
	render::transition(commands_, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
	if (const VkResult r = vkEndCommandBuffer(commands_); r != VK_SUCCESS) {
		return render::failed("vkEndCommandBuffer", r);
	}
	const VkSemaphore wait = acquired_.get();
	const VkSemaphore signal = rendered_[index].get();
	const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
	VkSubmitInfo submit{};
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.waitSemaphoreCount = 1;
	submit.pWaitSemaphores = &wait;
	submit.pWaitDstStageMask = &stage;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &commands_;
	submit.signalSemaphoreCount = 1;
	submit.pSignalSemaphores = &signal;
	if (const VkResult r = vkQueueSubmit(device_->queue(), 1, &submit, fence_.get()); r != VK_SUCCESS) {
		return render::failed("vkQueueSubmit", r);
	}
	const VkSwapchainKHR swapchain = swapchain_.get();
	VkPresentInfoKHR info{};
	info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	info.waitSemaphoreCount = 1;
	info.pWaitSemaphores = &signal;
	info.swapchainCount = 1;
	info.pSwapchains = &swapchain;
	info.pImageIndices = &index;
	const VkResult presented = vkQueuePresentKHR(device_->queue(), &info);
	// One frame in flight: simple, and the renderer's buffers are free again when this returns.
	const VkFence fence = fence_.get();
	const VkResult waited = vkWaitForFences(vk, 1, &fence, VK_TRUE, UINT64_MAX);
	vkResetFences(vk, 1, &fence);
	if (waited != VK_SUCCESS) {
		return render::failed("vkWaitForFences", waited);
	}
	if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
		vkDeviceWaitIdle(vk);
		swapchain_.reset();
	} else if (presented != VK_SUCCESS) {
		return render::failed("vkQueuePresentKHR", presented);
	}
	return {};
}

}  // namespace socom::platform
