#pragma once

#include <vulkan/vulkan.h>

#include <expected>
#include <memory>
#include <utility>

#include "render/backend.h"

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

// The instance, device and queue. Everything made from a device must be destroyed before it.
class VulkanDevice final : public Device {
public:
	// Instance extensions are for a window; software takes a CPU device, for tests.
	[[nodiscard]] static std::expected<std::unique_ptr<VulkanDevice>, Error> make(const std::vector<const char *> &instanceExtensions, bool software);
	~VulkanDevice() override;

	const std::string &name() const override { return name_; }
	Api api() const override { return Api::Vulkan; }
	bool hardware() const override { return hardware_; }
	[[nodiscard]] std::expected<std::unique_ptr<Backend>, Error> makeBackend(const Settings &settings) const override;

	VkInstance instance() const { return instance_; }
	VkPhysicalDevice physical() const { return physical_; }
	VkDevice get() const { return device_; }
	VkQueue queue() const { return queue_; }
	std::uint32_t family() const { return family_; }
	// The largest supported sample count that is not above wanted.
	VkSampleCountFlagBits samples(std::uint32_t wanted) const;

	// Waits until nothing that was submitted is under way, before what it may use goes. Costs nothing if nothing was since the last time.
	void settle() const;
	void submitted() const { busy_ = true; }

	[[nodiscard]] std::expected<Memory, Error> allocate(const VkMemoryRequirements &needs, VkMemoryPropertyFlags flags) const;

private:
	VulkanDevice() = default;
	VkInstance instance_ = VK_NULL_HANDLE;
	VkPhysicalDevice physical_ = VK_NULL_HANDLE;
	VkDevice device_ = VK_NULL_HANDLE;
	VkQueue queue_ = VK_NULL_HANDLE;
	std::uint32_t family_ = 0;
	std::string name_;
	bool hardware_ = false;
	mutable bool busy_ = false;  // something was submitted and not waited for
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

[[nodiscard]] std::expected<Buffer, Error> makeHostBuffer(const VulkanDevice &device, VkDeviceSize size, VkBufferUsageFlags usage);
// Which only the device sees.
[[nodiscard]] std::expected<Buffer, Error> makeDeviceBuffer(const VulkanDevice &device, VkDeviceSize size, VkBufferUsageFlags usage);
[[nodiscard]] std::expected<Image, Error> makeImage(const VulkanDevice &device, Extent extent, VkFormat format,
													VkSampleCountFlagBits samples, VkImageUsageFlags usage,
													VkImageAspectFlags aspect);

// Moves a color image between layouts, waiting for and blocking everything.
void transition(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to,
				VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT);

}  // namespace socom::render
