#pragma once

#include <functional>
#include <optional>

#include "render/vulkan.h"

namespace socom::render {

class VulkanRenderer;

struct VulkanTexture final : TextureData {
	Image image;
	SamplerHandle sampler;
	SetPoolHandle pool;
	VkDescriptorSet set = VK_NULL_HANDLE;
};

class VulkanRenderer final : public Backend {
public:
	[[nodiscard]] static std::expected<std::unique_ptr<VulkanRenderer>, Error> make(const VulkanDevice &device, const Settings &settings);

	std::uint32_t samples() const override { return static_cast<std::uint32_t>(samples_); }
	[[nodiscard]] std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture, const Sampling &sampling) override;
	[[nodiscard]] std::expected<Picture, Error> render(const Scene &scene) override;

	// Checks the scene, then records drawing it. The result is left in image(), in TRANSFER_SRC layout.
	// The commands must finish before the next call.
	[[nodiscard]] std::expected<void, Error> record(VkCommandBuffer commands, const Scene &scene);
	VkImage image() const { return resolved_.handle.get(); }

private:
	explicit VulkanRenderer(const VulkanDevice &device) : device_(&device) {}
	[[nodiscard]] std::expected<void, Error> makePipeline();
	// Records with the function, submits, and waits for the device.
	[[nodiscard]] std::expected<void, Error> run(const std::function<std::expected<void, Error>(VkCommandBuffer)> &recorder);

	const VulkanDevice *device_;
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
	std::unique_ptr<TextureData> white_;
};

}  // namespace socom::render
