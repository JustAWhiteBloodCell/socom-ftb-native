#pragma once

#include <functional>
#include <optional>

#include "render/vulkan.h"

namespace socom::render {

class VulkanRenderer;

// What a picture that is still being drawn may use: it goes only after that.
struct VulkanTexture final : TextureData {
	explicit VulkanTexture(const VulkanDevice &made) : device(&made) {}
	VulkanTexture(const VulkanTexture &) = delete;
	VulkanTexture &operator=(const VulkanTexture &) = delete;
	~VulkanTexture() override { device->settle(); }
	const VulkanDevice *device;
	Image image;
	SamplerHandle sampler;
	SetPoolHandle pool;
	VkDescriptorSet set = VK_NULL_HANDLE;
};

struct VulkanGeometry final : GeometryData {
	explicit VulkanGeometry(const VulkanDevice &made) : device(&made) {}
	VulkanGeometry(const VulkanGeometry &) = delete;
	VulkanGeometry &operator=(const VulkanGeometry &) = delete;
	~VulkanGeometry() override { device->settle(); }
	const VulkanDevice *device;
	Buffer vertices, indices;
};

class VulkanRenderer final : public Backend {
public:
	// So many pictures can be under way at a time.
	static constexpr std::size_t kFrames = 2;

	~VulkanRenderer() override { device_->settle(); }
	[[nodiscard]] static std::expected<std::unique_ptr<VulkanRenderer>, Error> make(const VulkanDevice &device, const Settings &settings);

	std::uint32_t samples() const override { return static_cast<std::uint32_t>(samples_); }
	[[nodiscard]] std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture, const Sampling &sampling) override;
	[[nodiscard]] std::expected<std::unique_ptr<GeometryData>, Error> makeGeometry(std::span<const std::byte> vertices, std::span<const std::uint32_t> indices, bool bodies) override;
	[[nodiscard]] std::expected<Picture, Error> render(const Scene &scene) override;
	[[nodiscard]] std::expected<void, Error> finish(const Scene &scene) override;

	// Checks the scene, then records drawing it. The result is left in image(), in TRANSFER_SRC layout.
	// frame: below kFrames. The commands must finish before the next call with the same.
	[[nodiscard]] std::expected<void, Error> record(VkCommandBuffer commands, const Scene &scene, std::size_t frame);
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
	SetLayoutHandle setLayout_, rowsLayout_;
	SetPoolHandle rowsPool_;
	LayoutHandle layout_;
	std::array<std::array<std::array<PipelineHandle, 5>, kLeastAlpha.size()>, 2> pipelines_;  // by whether they are for bodies, Discard and Blend
	// What is sent for each picture.
	struct Stream {
		std::optional<Buffer> vertices, indices, rows;
		VkDescriptorSet rowsSet = VK_NULL_HANDLE;
	};
	std::array<Stream, kFrames> streams_;
	PoolHandle pool_;
	FenceHandle fence_;
	std::unique_ptr<TextureData> white_;
};

}  // namespace socom::render
