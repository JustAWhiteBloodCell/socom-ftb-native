#include "render/vulkan.h"

#ifdef __APPLE__
#include <algorithm>
#include <string_view>
#endif

namespace socom::render {

std::unexpected<Error> failed(const char *what, VkResult result) {
	return std::unexpected(Error{std::string(what) + " failed: VkResult " + std::to_string(static_cast<int>(result))});
}

VulkanDevice::~VulkanDevice() {
	if (device_ != VK_NULL_HANDLE) {
		vkDeviceWaitIdle(device_);
		vkDestroyDevice(device_, nullptr);
	}
	if (instance_ != VK_NULL_HANDLE) {
		vkDestroyInstance(instance_, nullptr);
	}
}

std::expected<std::unique_ptr<VulkanDevice>, Error> VulkanDevice::make(const std::vector<const char *> &instanceExtensions, bool software) {
	std::unique_ptr<VulkanDevice> device(new VulkanDevice());
	const VkApplicationInfo app{.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pNext = nullptr, .pApplicationName = "socom-me",
								.applicationVersion = 0, .pEngineName = "socom-me", .engineVersion = 0,
								.apiVersion = VK_API_VERSION_1_3};
	VkInstanceCreateInfo instanceInfo{};
	instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	instanceInfo.pApplicationInfo = &app;
	std::vector<const char *> wanted = instanceExtensions;
#ifdef __APPLE__
	// The drivers there are on top of Metal, and are listed only for who asks. Window systems may have asked already.
	if (std::ranges::none_of(wanted, [](const char *one) { return std::string_view(one) == VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME; })) {
		wanted.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
	}
	instanceInfo.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif
	instanceInfo.enabledExtensionCount = static_cast<std::uint32_t>(wanted.size());
	instanceInfo.ppEnabledExtensionNames = wanted.data();
	if (const VkResult r = vkCreateInstance(&instanceInfo, nullptr, &device->instance_); r != VK_SUCCESS) {
		return failed("vkCreateInstance", r);
	}

	std::uint32_t count = 0;
	vkEnumeratePhysicalDevices(device->instance_, &count, nullptr);
	std::vector<VkPhysicalDevice> all(count);
	vkEnumeratePhysicalDevices(device->instance_, &count, all.data());
	int best = -1;
	for (VkPhysicalDevice candidate : all) {
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(candidate, &properties);
		const bool cpu = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
		if (properties.apiVersion < VK_API_VERSION_1_3 || (software && !cpu)) {
			continue;
		}
		std::uint32_t families = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &families, nullptr);
		std::vector<VkQueueFamilyProperties> queues(families);
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &families, queues.data());
		for (std::uint32_t i = 0; i < families; ++i) {
			const int score = cpu ? 0 : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
			if ((queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0 && score > best) {
				best = score;
				device->physical_ = candidate;
				device->family_ = i;
				device->name_ = properties.deviceName;
				device->hardware_ = !cpu;
			}
		}
	}
	if (best < 0) {
		return std::unexpected(Error{"no Vulkan 1.3 device with a graphics queue"});
	}

	const float priority = 1;
	VkDeviceQueueCreateInfo queueInfo{};
	queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queueInfo.queueFamilyIndex = device->family_;
	queueInfo.queueCount = 1;
	queueInfo.pQueuePriorities = &priority;
	VkPhysicalDeviceVulkan13Features features{};
	features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
	features.dynamicRendering = VK_TRUE;
	features.synchronization2 = VK_TRUE;
	VkDeviceCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	info.pNext = &features;
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queueInfo;
	std::vector<const char *> extensions;
	// A caller that brought instance extensions wants a window.
	if (!instanceExtensions.empty()) {
		extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
	}
#ifdef __APPLE__
	// Must be asked for where it is offered, and only there. Its name is in no header that is not for betas.
	std::uint32_t offered = 0;
	vkEnumerateDeviceExtensionProperties(device->physical_, nullptr, &offered, nullptr);
	std::vector<VkExtensionProperties> offers(offered);
	vkEnumerateDeviceExtensionProperties(device->physical_, nullptr, &offered, offers.data());
	if (std::ranges::any_of(offers, [](const VkExtensionProperties &one) { return std::string_view(one.extensionName) == "VK_KHR_portability_subset"; })) {
		extensions.push_back("VK_KHR_portability_subset");
	}
#endif
	info.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
	info.ppEnabledExtensionNames = extensions.data();
	if (const VkResult r = vkCreateDevice(device->physical_, &info, nullptr, &device->device_); r != VK_SUCCESS) {
		return failed("vkCreateDevice", r);
	}
	vkGetDeviceQueue(device->device_, device->family_, 0, &device->queue_);
	return device;
}

VkSampleCountFlagBits VulkanDevice::samples(std::uint32_t wanted) const {
	VkPhysicalDeviceProperties properties{};
	vkGetPhysicalDeviceProperties(physical_, &properties);
	const VkSampleCountFlags supported =
		properties.limits.framebufferColorSampleCounts & properties.limits.framebufferDepthSampleCounts;
	for (const VkSampleCountFlagBits count : {VK_SAMPLE_COUNT_8_BIT, VK_SAMPLE_COUNT_4_BIT, VK_SAMPLE_COUNT_2_BIT}) {
		if (static_cast<std::uint32_t>(count) <= wanted && (supported & static_cast<VkSampleCountFlags>(count)) != 0) {
			return count;
		}
	}
	return VK_SAMPLE_COUNT_1_BIT;
}

std::expected<Memory, Error> VulkanDevice::allocate(const VkMemoryRequirements &needs, VkMemoryPropertyFlags flags) const {
	VkPhysicalDeviceMemoryProperties properties{};
	vkGetPhysicalDeviceMemoryProperties(physical_, &properties);
	for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
		if ((needs.memoryTypeBits >> i & 1) == 0 || (properties.memoryTypes[i].propertyFlags & flags) != flags) {
			continue;
		}
		VkMemoryAllocateInfo info{};
		info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		info.allocationSize = needs.size;
		info.memoryTypeIndex = i;
		VkDeviceMemory memory = VK_NULL_HANDLE;
		if (const VkResult r = vkAllocateMemory(device_, &info, nullptr, &memory); r != VK_SUCCESS) {
			return failed("vkAllocateMemory", r);
		}
		return Memory(device_, memory);
	}
	return std::unexpected(Error{"no suitable memory type"});
}

namespace {

std::expected<Buffer, Error> makeBuffer(const VulkanDevice &device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags kind) {
	VkBufferCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	info.size = size;
	info.usage = usage;
	VkBuffer handle = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateBuffer(device.get(), &info, nullptr, &handle); r != VK_SUCCESS) {
		return failed("vkCreateBuffer", r);
	}
	Buffer buffer;
	buffer.handle = BufferHandle(device.get(), handle);
	buffer.size = size;
	VkMemoryRequirements needs{};
	vkGetBufferMemoryRequirements(device.get(), handle, &needs);
	auto memory = device.allocate(needs, kind);
	if (!memory) {
		return std::unexpected(memory.error());
	}
	buffer.memory = std::move(*memory);
	if (const VkResult r = vkBindBufferMemory(device.get(), handle, buffer.memory.get(), 0); r != VK_SUCCESS) {
		return failed("vkBindBufferMemory", r);
	}
	return buffer;
}

}  // namespace

std::expected<Buffer, Error> makeHostBuffer(const VulkanDevice &device, VkDeviceSize size, VkBufferUsageFlags usage) {
	auto buffer = makeBuffer(device, size, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
	if (!buffer) {
		return buffer;
	}
	if (const VkResult r = vkMapMemory(device.get(), buffer->memory.get(), 0, VK_WHOLE_SIZE, 0, &buffer->mapped); r != VK_SUCCESS) {
		return failed("vkMapMemory", r);
	}
	return buffer;
}

std::expected<Buffer, Error> makeDeviceBuffer(const VulkanDevice &device, VkDeviceSize size, VkBufferUsageFlags usage) {
	return makeBuffer(device, size, usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

void VulkanDevice::settle() const {
	if (busy_) {
		vkDeviceWaitIdle(device_);
		busy_ = false;
	}
}

std::expected<Image, Error> makeImage(const VulkanDevice &device, Extent extent, VkFormat format, VkSampleCountFlagBits samples,
									  VkImageUsageFlags usage, VkImageAspectFlags aspect) {
	VkImageCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	info.imageType = VK_IMAGE_TYPE_2D;
	info.format = format;
	info.extent = {extent.width, extent.height, 1};
	info.mipLevels = 1;
	info.arrayLayers = 1;
	info.samples = samples;
	info.usage = usage;
	VkImage handle = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateImage(device.get(), &info, nullptr, &handle); r != VK_SUCCESS) {
		return failed("vkCreateImage", r);
	}
	Image image;
	image.handle = ImageHandle(device.get(), handle);
	VkMemoryRequirements needs{};
	vkGetImageMemoryRequirements(device.get(), handle, &needs);
	auto memory = device.allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
	if (!memory) {
		return std::unexpected(memory.error());
	}
	image.memory = std::move(*memory);
	if (const VkResult r = vkBindImageMemory(device.get(), handle, image.memory.get(), 0); r != VK_SUCCESS) {
		return failed("vkBindImageMemory", r);
	}
	VkImageViewCreateInfo view{};
	view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view.image = handle;
	view.viewType = VK_IMAGE_VIEW_TYPE_2D;
	view.format = format;
	view.subresourceRange = {aspect, 0, 1, 0, 1};
	VkImageView viewHandle = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateImageView(device.get(), &view, nullptr, &viewHandle); r != VK_SUCCESS) {
		return failed("vkCreateImageView", r);
	}
	image.view = ViewHandle(device.get(), viewHandle);
	return image;
}

void transition(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to, VkImageAspectFlags aspect) {
	VkImageMemoryBarrier2 barrier{};
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
	barrier.srcStageMask = barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	barrier.oldLayout = from;
	barrier.newLayout = to;
	barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange = {aspect, 0, 1, 0, 1};
	VkDependencyInfo info{};
	info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
	info.imageMemoryBarrierCount = 1;
	info.pImageMemoryBarriers = &barrier;
	vkCmdPipelineBarrier2(commands, &info);
}

}  // namespace socom::render
