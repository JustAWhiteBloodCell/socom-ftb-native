#pragma once

#include <functional>
#include <optional>

#include "render/vulkan.h"

namespace socom::render {

// An image on the device that repeats outside 0 to 1. Must be destroyed before its renderer.
class Texture {
private:
	friend class Renderer;
	Image image_;
	SamplerHandle sampler_;
	SetPoolHandle pool_;
	VkDescriptorSet set_ = VK_NULL_HANDLE;
};

// Draws a scene into its own image. Knows nothing about windows.
class Renderer {
public:
	// The device must outlive the renderer.
	[[nodiscard]] static std::expected<Renderer, Error> create(const Device &device, const Settings &settings);

	const Settings &settings() const { return settings_; }
	Extent extent() const { return extent_; }
	std::uint32_t samples() const { return static_cast<std::uint32_t>(samples_); }

	// Copies the picture to the device. Waits for it.
	[[nodiscard]] std::expected<Texture, Error> makeTexture(const Picture &picture, const Sampling &sampling);

	// Checks the scene, then records drawing it. The result is left in image(), in TRANSFER_SRC layout.
	// The commands must finish before the next call.
	[[nodiscard]] std::expected<void, Error> record(VkCommandBuffer commands, const Scene &scene);
	VkImage image() const { return resolved_.handle.get(); }

	// Draws and reads the picture back. Waits for the device.
	[[nodiscard]] std::expected<Picture, Error> render(const Scene &scene);

private:
	explicit Renderer(const Device &device) : device_(&device) {}
	[[nodiscard]] std::expected<void, Error> makePipeline();
	// Records with the function, submits, and waits for the device.
	[[nodiscard]] std::expected<void, Error> run(const std::function<std::expected<void, Error>(VkCommandBuffer)> &recorder);

	const Device *device_;
	Settings settings_;
	Extent extent_;
	VkSampleCountFlagBits samples_ = VK_SAMPLE_COUNT_1_BIT;
	Image resolved_;
	Image multisampled_;  // only with more than one sample
	Image depth_;
	SetLayoutHandle setLayout_;
	LayoutHandle layout_;
	std::array<PipelineHandle, 5> pipelines_;  // by Blend
	std::optional<Buffer> vertices_;
	std::optional<Buffer> indices_;
	PoolHandle pool_;
	FenceHandle fence_;
	std::optional<Texture> white_;
};

}  // namespace socom::render
