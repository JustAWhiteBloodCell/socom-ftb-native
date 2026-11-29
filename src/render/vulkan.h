#pragma once

#include <vulkan/vulkan.h>

#include <expected>
#include <memory>
#include <utility>

#include "render/types.h"

namespace socom::render {

// Owns a Vulkan object that is destroyed through its device.
template <typename T, void(VKAPI_PTR *Destroy)(VkDevice, T, const VkAllocationCallbacks *)>
class Handle {
public:
	Handle() = default;
	Handle(VkDevice device, T value) : device_(device), value_(value) {}
	Handle(Handle &&other) noexcept : device_(other.device_), value_(std::exchange(other.value_, T{})) {}
	Handle &operator=(Handle &&other) noexcept {
		if (this != &other) {
			reset();
			device_ = other.device_;
			value_ = std::exchange(other.value_, T{});
		}
		return *this;
	}
	~Handle() { reset(); }

	T get() const { return value_; }
	explicit operator bool() const { return value_ != T{}; }
	void reset() {
		if (value_ != T{}) {
			Destroy(device_, std::exchange(value_, T{}), nullptr);
		}
	}

private:
	VkDevice device_ = VK_NULL_HANDLE;
	T value_{};
};

using Memory = Handle<VkDeviceMemory, vkFreeMemory>;
using ImageHandle = Handle<VkImage, vkDestroyImage>;
using ViewHandle = Handle<VkImageView, vkDestroyImageView>;
using BufferHandle = Handle<VkBuffer, vkDestroyBuffer>;
using ShaderHandle = Handle<VkShaderModule, vkDestroyShaderModule>;
using LayoutHandle = Handle<VkPipelineLayout, vkDestroyPipelineLayout>;
using SamplerHandle = Handle<VkSampler, vkDestroySampler>;
using SetLayoutHandle = Handle<VkDescriptorSetLayout, vkDestroyDescriptorSetLayout>;
using SetPoolHandle = Handle<VkDescriptorPool, vkDestroyDescriptorPool>;
using PipelineHandle = Handle<VkPipeline, vkDestroyPipeline>;
using PoolHandle = Handle<VkCommandPool, vkDestroyCommandPool>;
using FenceHandle = Handle<VkFence, vkDestroyFence>;
using SemaphoreHandle = Handle<VkSemaphore, vkDestroySemaphore>;
using SwapchainHandle = Handle<VkSwapchainKHR, vkDestroySwapchainKHR>;

[[nodiscard]] std::unexpected<Error> failed(const char *what, VkResult result);

// The instance, device and queue. Everything made from a Device must be destroyed before it.
class Device {
public:
	struct Options {
		std::vector<const char *> instanceExtensions;
		bool software = false;  // take a CPU device, for tests
	};

	[[nodiscard]] static std::expected<std::unique_ptr<Device>, Error> create(const Options &options);
	Device(const Device &) = delete;
	Device &operator=(const Device &) = delete;
	~Device();

	VkInstance instance() const { return instance_; }
	VkPhysicalDevice physical() const { return physical_; }
	VkDevice get() const { return device_; }
	VkQueue queue() const { return queue_; }
	std::uint32_t family() const { return family_; }
	const std::string &name() const { return name_; }
	// The largest supported sample count that is not above wanted.
	VkSampleCountFlagBits samples(std::uint32_t wanted) const;

	[[nodiscard]] std::expected<Memory, Error> allocate(const VkMemoryRequirements &needs, VkMemoryPropertyFlags flags) const;

private:
	Device() = default;
	VkInstance instance_ = VK_NULL_HANDLE;
	VkPhysicalDevice physical_ = VK_NULL_HANDLE;
	VkDevice device_ = VK_NULL_HANDLE;
	VkQueue queue_ = VK_NULL_HANDLE;
	std::uint32_t family_ = 0;
	std::string name_;
};

struct Buffer {
	BufferHandle handle;
	Memory memory;
	void *mapped = nullptr;
	VkDeviceSize size = 0;
};

struct Image {
	ImageHandle handle;
	Memory memory;
	ViewHandle view;
};

[[nodiscard]] std::expected<Buffer, Error> makeHostBuffer(const Device &device, VkDeviceSize size, VkBufferUsageFlags usage);
[[nodiscard]] std::expected<Image, Error> makeImage(const Device &device, Extent extent, VkFormat format,
													VkSampleCountFlagBits samples, VkImageUsageFlags usage,
													VkImageAspectFlags aspect);

// Moves a color image between layouts, waiting for and blocking everything.
void transition(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to,
				VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT);

}  // namespace socom::render
