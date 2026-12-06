#include "render/vulkan_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "render/phases.h"

namespace socom::render {

namespace {

// Plain UNORM: the PSP blends and stores colors without gamma.
constexpr VkFormat kColor = VK_FORMAT_R8G8B8A8_UNORM;

// 16 bits are the PSP's, and always supported. 32 are nearly always.
VkFormat depthFormat(const VulkanDevice &device, const Settings &settings) {
	VkFormatProperties properties;
	vkGetPhysicalDeviceFormatProperties(device.physical(), VK_FORMAT_D32_SFLOAT, &properties);
	const bool fine = (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0;
	return settings.fineDepth && fine ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_D16_UNORM;
}

constexpr std::uint32_t kVertexCode[] =
#include "color.vert.inc"
	;
constexpr std::uint32_t kBodyCode[] =
#include "body.vert.inc"
	;
constexpr std::uint32_t kFragmentCode[] =
#include "color.frag.inc"
	;

constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// What the shaders read. The two are apart: a fragment's vec3 has to start at a multiple of 16.
struct VertexPush {
	Matrix transform;
	std::array<float, 2> fog;
	std::array<float, 2> uvShift;
	std::uint32_t body;
	std::array<std::uint32_t, 3> unused;
};
struct FragmentPush {
	std::array<float, 3> fogColor;
	float unused;
};
constexpr std::uint32_t kFragmentPush = 96;
static_assert(sizeof(VertexPush) == kFragmentPush && sizeof(FragmentPush) == 16);

std::expected<ShaderHandle, Error> makeShader(const VulkanDevice &device, std::span<const std::uint32_t> code) {
	VkShaderModuleCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = code.size_bytes();
	info.pCode = code.data();
	VkShaderModule shader = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateShaderModule(device.get(), &info, nullptr, &shader); r != VK_SUCCESS) {
		return failed("vkCreateShaderModule", r);
	}
	return ShaderHandle(device.get(), shader);
}

// Replaces the buffer if it is too small, and copies data in. Says whether it did.
std::expected<bool, Error> upload(const VulkanDevice &device, std::optional<Buffer> &buffer, std::span<const std::byte> data,
								  VkBufferUsageFlags usage) {
	const bool other = !buffer || buffer->size < data.size();
	if (other) {
		// With room, as the next picture may need a little more.
		auto made = makeHostBuffer(device, std::max<VkDeviceSize>(data.size() + data.size() / 2, 64 * 1024), usage);
		if (!made) {
			return std::unexpected(made.error());
		}
		buffer = std::move(*made);
	}
	std::memcpy(buffer->mapped, data.data(), data.size());
	return other;
}

}  // namespace

std::expected<std::unique_ptr<Backend>, Error> VulkanDevice::makeBackend(const Settings &settings) const { return VulkanRenderer::make(*this, settings); }

std::expected<std::unique_ptr<VulkanRenderer>, Error> VulkanRenderer::make(const VulkanDevice &device, const Settings &settings) {
	std::unique_ptr<VulkanRenderer> made(new VulkanRenderer(device));
	VulkanRenderer &renderer = *made;
	renderer.settings_ = settings;
	renderer.extent_ = extentOf(settings);
	renderer.samples_ = device.samples(settings.samples);
	auto resolved = makeImage(device, renderer.extent_, kColor, VK_SAMPLE_COUNT_1_BIT,
							  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	auto depth = makeImage(device, renderer.extent_, depthFormat(device, settings), renderer.samples_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
						   VK_IMAGE_ASPECT_DEPTH_BIT);
	if (!resolved || !depth) {
		return std::unexpected(!resolved ? resolved.error() : depth.error());
	}
	renderer.resolved_ = std::move(*resolved);
	renderer.depth_ = std::move(*depth);
	if (renderer.samples_ != VK_SAMPLE_COUNT_1_BIT) {
		auto multisampled = makeImage(device, renderer.extent_, kColor, renderer.samples_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
									  VK_IMAGE_ASPECT_COLOR_BIT);
		if (!multisampled) {
			return std::unexpected(multisampled.error());
		}
		renderer.multisampled_ = std::move(*multisampled);
	}
	if (auto done = renderer.makePipeline(); !done) {
		return std::unexpected(done.error());
	}

	VkCommandPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	poolInfo.queueFamilyIndex = device.family();
	VkCommandPool pool = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateCommandPool(device.get(), &poolInfo, nullptr, &pool); r != VK_SUCCESS) {
		return failed("vkCreateCommandPool", r);
	}
	renderer.pool_ = PoolHandle(device.get(), pool);
	VkFenceCreateInfo fenceInfo{};
	fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	VkFence fence = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateFence(device.get(), &fenceInfo, nullptr, &fence); r != VK_SUCCESS) {
		return failed("vkCreateFence", r);
	}
	renderer.fence_ = FenceHandle(device.get(), fence);
	auto white = renderer.makeTexture({{1, 1}, {255, 255, 255, 255}}, {});
	if (!white) {
		return std::unexpected(white.error());
	}
	renderer.white_ = std::move(*white);
	return made;
}

std::expected<void, Error> VulkanRenderer::makePipeline() {
	auto vertex = makeShader(*device_, kVertexCode);
	auto body = makeShader(*device_, kBodyCode);
	auto fragment = makeShader(*device_, kFragmentCode);
	if (!vertex || !body || !fragment) {
		return std::unexpected(!vertex ? vertex.error() : !body ? body.error() : fragment.error());
	}
	VkDescriptorSetLayoutBinding slot{};
	slot.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	slot.descriptorCount = 1;
	slot.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutCreateInfo setInfo{};
	setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	setInfo.bindingCount = 1;
	setInfo.pBindings = &slot;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorSetLayout(device_->get(), &setInfo, nullptr, &setLayout); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorSetLayout", r);
	}
	setLayout_ = SetLayoutHandle(device_->get(), setLayout);
	slot.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	slot.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
	VkDescriptorSetLayout rowsLayout = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorSetLayout(device_->get(), &setInfo, nullptr, &rowsLayout); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorSetLayout", r);
	}
	rowsLayout_ = SetLayoutHandle(device_->get(), rowsLayout);
	const VkDescriptorPoolSize rowsSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kFrames};
	VkDescriptorPoolCreateInfo rowsInfo{};
	rowsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	rowsInfo.maxSets = kFrames;
	rowsInfo.poolSizeCount = 1;
	rowsInfo.pPoolSizes = &rowsSize;
	VkDescriptorPool rowsPool = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorPool(device_->get(), &rowsInfo, nullptr, &rowsPool); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorPool", r);
	}
	rowsPool_ = SetPoolHandle(device_->get(), rowsPool);
	for (Stream &stream : streams_) {
		VkDescriptorSetAllocateInfo allocate{};
		allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		allocate.descriptorPool = rowsPool;
		allocate.descriptorSetCount = 1;
		allocate.pSetLayouts = &rowsLayout;
		if (const VkResult r = vkAllocateDescriptorSets(device_->get(), &allocate, &stream.rowsSet); r != VK_SUCCESS) {
			return failed("vkAllocateDescriptorSets", r);
		}
	}
	const std::array<VkDescriptorSetLayout, 2> setLayouts{setLayout, rowsLayout};
	const std::array<VkPushConstantRange, 2> push{{
		{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VertexPush)},
		{VK_SHADER_STAGE_FRAGMENT_BIT, kFragmentPush, sizeof(FragmentPush)},
	}};
	VkPipelineLayoutCreateInfo layoutInfo{};
	layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layoutInfo.setLayoutCount = static_cast<std::uint32_t>(setLayouts.size());
	layoutInfo.pSetLayouts = setLayouts.data();
	layoutInfo.pushConstantRangeCount = static_cast<std::uint32_t>(push.size());
	layoutInfo.pPushConstantRanges = push.data();
	VkPipelineLayout layout = VK_NULL_HANDLE;
	if (const VkResult r = vkCreatePipelineLayout(device_->get(), &layoutInfo, nullptr, &layout); r != VK_SUCCESS) {
		return failed("vkCreatePipelineLayout", r);
	}
	layout_ = LayoutHandle(device_->get(), layout);

	std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
	for (auto &stage : stages) {
		stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage.pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragment->get();

	const std::array<VkVertexInputBindingDescription, 2> bindings{{{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}, {0, sizeof(BodyVertex), VK_VERTEX_INPUT_RATE_VERTEX}}};
	const std::array<VkVertexInputAttributeDescription, 3> attributes{{
		{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
		{1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color)},
		{2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
	}};
	const std::array<VkVertexInputAttributeDescription, 8> bodyAttributes{{
		{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BodyVertex, position)},
		{1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(BodyVertex, color)},
		{2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(BodyVertex, uv)},
		{3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(BodyVertex, normal)},
		{4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(BodyVertex, weights)},
		{5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(BodyVertex, weights) + 16},
		{6, 0, VK_FORMAT_R16G16B16A16_UINT, offsetof(BodyVertex, bones)},
		{7, 0, VK_FORMAT_R16G16B16A16_UINT, offsetof(BodyVertex, bones) + 8},
	}};
	static_assert(offsetof(BodyVertex, lit) == offsetof(BodyVertex, normal) + 12);
	VkPipelineVertexInputStateCreateInfo input{};
	input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	input.vertexBindingDescriptionCount = 1;
	VkPipelineInputAssemblyStateCreateInfo assembly{};
	assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	const VkViewport viewport{0, 0, static_cast<float>(extent_.width), static_cast<float>(extent_.height), 0, 1};
	const VkRect2D scissor{{0, 0}, {extent_.width, extent_.height}};
	VkPipelineViewportStateCreateInfo view{};
	view.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	view.viewportCount = view.scissorCount = 1;
	view.pViewports = &viewport;
	view.pScissors = &scissor;
	VkPipelineRasterizationStateCreateInfo raster{};
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	raster.lineWidth = 1;
	VkPipelineMultisampleStateCreateInfo multisample{};
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = samples_;
	VkPipelineDepthStencilStateCreateInfo depth{};
	depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
	depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
	VkPipelineColorBlendAttachmentState attachment{};
	attachment.colorWriteMask =
		VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
	VkPipelineColorBlendStateCreateInfo blend{};
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.attachmentCount = 1;
	blend.pAttachments = &attachment;
	const std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE};
	VkPipelineDynamicStateCreateInfo dynamic{};
	dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
	dynamic.pDynamicStates = dynamicStates.data();
	VkPipelineRenderingCreateInfo rendering{};
	rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
	rendering.colorAttachmentCount = 1;
	rendering.pColorAttachmentFormats = &kColor;
	rendering.depthAttachmentFormat = depthFormat(*device_, settings_);

	VkGraphicsPipelineCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.pNext = &rendering;
	info.stageCount = static_cast<std::uint32_t>(stages.size());
	info.pStages = stages.data();
	info.pVertexInputState = &input;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &view;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pDepthStencilState = &depth;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	// A shader that can discard keeps the card from dropping what is hidden before it is shaded, so there is one that cannot.
	struct Special {
		float least = 0;
		VkBool32 sixteenBit = VK_FALSE;
	} constants{0, settings_.sixteenBit ? VK_TRUE : VK_FALSE};
	const std::array<VkSpecializationMapEntry, 2> entries{{{0, offsetof(Special, least), sizeof(float)}, {1, offsetof(Special, sixteenBit), sizeof(VkBool32)}}};
	float &least = constants.least;
	const VkSpecializationInfo special{static_cast<std::uint32_t>(entries.size()), entries.data(), sizeof(constants), &constants};
	stages[1].pSpecializationInfo = &special;
	constexpr std::size_t kBlends = 5;
	for (std::size_t i = 0; i < kBlends * kLeastAlpha.size() * pipelines_.size(); ++i) {
		const bool bodies = i >= kLeastAlpha.size() * kBlends;
		const std::size_t discard = i / kBlends % kLeastAlpha.size();
		least = kLeastAlpha[discard];
		const auto mode = static_cast<Blend>(i % kBlends);
		stages[0].module = bodies ? body->get() : vertex->get();
		input.pVertexBindingDescriptions = &bindings[bodies];
		input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(bodies ? bodyAttributes.size() : attributes.size());
		input.pVertexAttributeDescriptions = bodies ? bodyAttributes.data() : attributes.data();
		const bool scaled = mode == Blend::Mix || mode == Blend::Add || mode == Blend::Subtract;
		attachment.blendEnable = mode == Blend::None ? VK_FALSE : VK_TRUE;
		attachment.srcColorBlendFactor = scaled ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
		attachment.dstColorBlendFactor = mode == Blend::Mix ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
		attachment.colorBlendOp = mode == Blend::Subtract ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
		// Blending leaves the picture's alpha alone, as the PSP does.
		attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		attachment.alphaBlendOp = VK_BLEND_OP_ADD;
		VkPipeline pipeline = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateGraphicsPipelines(device_->get(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline); r != VK_SUCCESS) {
			return failed("vkCreateGraphicsPipelines", r);
		}
		pipelines_[bodies][discard][i % kBlends] = PipelineHandle(device_->get(), pipeline);
	}
	return {};
}

std::expected<void, Error> VulkanRenderer::record(VkCommandBuffer commands, const Scene &scene, std::size_t frame) {
	if (auto fine = checkScene(scene); !fine) {
		return fine;
	}
	lap(scene.phases, "check");
	Stream &stream = streams_[frame];
	if (!scene.indices.empty()) {
		auto vertices = upload(*device_, stream.vertices, std::as_bytes(scene.vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
		if (!vertices) {
			return std::unexpected(vertices.error());
		}
		auto indices = upload(*device_, stream.indices, std::as_bytes(scene.indices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
		if (!indices) {
			return std::unexpected(indices.error());
		}
	}
	if (!scene.rows.empty()) {
		const auto rows = upload(*device_, stream.rows, std::as_bytes(scene.rows), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
		if (!rows) {
			return std::unexpected(rows.error());
		}
		if (*rows) {
			const VkDescriptorBufferInfo bound{stream.rows->handle.get(), 0, VK_WHOLE_SIZE};
			VkWriteDescriptorSet write{};
			write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			write.dstSet = stream.rowsSet;
			write.descriptorCount = 1;
			write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			write.pBufferInfo = &bound;
			vkUpdateDescriptorSets(device_->get(), 1, &write, 0, nullptr);
		}
	}

	lap(scene.phases, "upload");
	const bool multisampled = static_cast<bool>(multisampled_.handle);
	transition(commands, resolved_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	if (multisampled) {
		transition(commands, multisampled_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	}
	transition(commands, depth_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_ASPECT_DEPTH_BIT);

	VkRenderingAttachmentInfo color{};
	color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	color.imageView = multisampled ? multisampled_.view.get() : resolved_.view.get();
	color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	color.storeOp = multisampled ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
	std::memcpy(color.clearValue.color.float32, scene.clear.data(), sizeof(scene.clear));
	if (multisampled) {
		color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
		color.resolveImageView = resolved_.view.get();
		color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	}
	VkRenderingAttachmentInfo depth{};
	depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	depth.imageView = depth_.view.get();
	depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	depth.clearValue.depthStencil.depth = 1;
	VkRenderingInfo info{};
	info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
	info.renderArea = {{0, 0}, {extent_.width, extent_.height}};
	info.layerCount = 1;
	info.colorAttachmentCount = 1;
	info.pColorAttachments = &color;
	info.pDepthAttachment = &depth;
	vkCmdBeginRendering(commands, &info);
	const float range = scene.fog.end - scene.fog.start;
	const bool foggy = range > 0;
	VertexPush vertexPush{scene.transform, {}, {}, 0, {}};
	const FragmentPush fragmentPush{scene.fog.color, 0};
	vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_FRAGMENT_BIT, kFragmentPush, sizeof(fragmentPush), &fragmentPush);
	if (!scene.rows.empty()) {
		vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_.get(), 1, 1, &stream.rowsSet, 0, nullptr);
	}
	// Only what is not as in the batch before.
	const Batch *before = nullptr;
	for (const Batch &batch : scene.batches) {
		if (batch.count == 0) {
			continue;
		}
		const Material &material = batch.material;
		const Material *last = before != nullptr ? &before->material : nullptr;
		if (before == nullptr || before->geometry != batch.geometry) {
			const auto *still = batch.geometry != nullptr ? &static_cast<const VulkanGeometry &>(batch.geometry->data()) : nullptr;
			const VkBuffer buffer = still != nullptr ? still->vertices.handle.get() : stream.vertices->handle.get();
			const VkDeviceSize offset = 0;
			vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &offset);
			vkCmdBindIndexBuffer(commands, still != nullptr ? still->indices.handle.get() : stream.indices->handle.get(), 0, VK_INDEX_TYPE_UINT32);
		}
		const bool bodies = batch.geometry != nullptr && batch.geometry->rows() != 0;
		const bool wereBodies = before != nullptr && before->geometry != nullptr && before->geometry->rows() != 0;
		if (last == nullptr || last->blend != material.blend || last->discard != material.discard || bodies != wereBodies) {
			vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines_[bodies][static_cast<std::size_t>(material.discard)][static_cast<std::size_t>(material.blend)].get());
		}
		if (last == nullptr || last->texture != material.texture) {
			const TextureData &texture = material.texture != nullptr ? material.texture->data() : *white_;
			const VkDescriptorSet set = static_cast<const VulkanTexture &>(texture).set;
			vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_.get(), 0, 1, &set, 0, nullptr);
		}
		if (last == nullptr || last->hideClockwise != material.hideClockwise) {
			vkCmdSetCullMode(commands, material.hideClockwise ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE);
		}
		if (last == nullptr || last->writeDepth != material.writeDepth) {
			vkCmdSetDepthWriteEnable(commands, material.writeDepth ? VK_TRUE : VK_FALSE);
		}
		if (last == nullptr || last->fogged != material.fogged || last->flat != material.flat || last->uvShift != material.uvShift || before->body != batch.body) {
			// Without fog all of it is seen.
			vertexPush.fog = foggy && material.fogged ? std::array{scene.fog.end / range, 1 / range} : std::array{1.0f, 0.0f};
			vertexPush.transform = material.flat ? kIdentity : scene.transform;
			vertexPush.uvShift = material.uvShift;
			vertexPush.body = batch.body;
			vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(vertexPush), &vertexPush);
		}
		vkCmdDrawIndexed(commands, batch.count, 1, batch.first, 0, 0);
		before = &batch;
	}
	vkCmdEndRendering(commands);
	transition(commands, resolved_.handle.get(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	lap(scene.phases, "record");
	return {};
}

std::expected<void, Error> VulkanRenderer::run(const std::function<std::expected<void, Error>(VkCommandBuffer)> &recorder) {
	if (const VkResult r = vkResetCommandPool(device_->get(), pool_.get(), VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT); r != VK_SUCCESS) {
		return failed("vkResetCommandPool", r);
	}
	VkCommandBufferAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = pool_.get();
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	VkCommandBuffer commands = VK_NULL_HANDLE;
	if (const VkResult r = vkAllocateCommandBuffers(device_->get(), &allocate, &commands); r != VK_SUCCESS) {
		return failed("vkAllocateCommandBuffers", r);
	}
	const auto finish = [&]() -> std::expected<void, Error> {
		VkCommandBufferBeginInfo begin{};
		begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		if (const VkResult r = vkBeginCommandBuffer(commands, &begin); r != VK_SUCCESS) {
			return failed("vkBeginCommandBuffer", r);
		}
		if (auto done = recorder(commands); !done) {
			return done;
		}
		if (const VkResult r = vkEndCommandBuffer(commands); r != VK_SUCCESS) {
			return failed("vkEndCommandBuffer", r);
		}
		VkSubmitInfo submit{};
		submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit.commandBufferCount = 1;
		submit.pCommandBuffers = &commands;
		if (const VkResult r = vkQueueSubmit(device_->queue(), 1, &submit, fence_.get()); r != VK_SUCCESS) {
			return failed("vkQueueSubmit", r);
		}
		const VkFence fence = fence_.get();
		const VkResult waited = vkWaitForFences(device_->get(), 1, &fence, VK_TRUE, UINT64_MAX);
		vkResetFences(device_->get(), 1, &fence);
		return waited == VK_SUCCESS ? std::expected<void, Error>{} : failed("vkWaitForFences", waited);
	};
	const auto done = finish();
	vkFreeCommandBuffers(device_->get(), pool_.get(), 1, &commands);
	return done;
}

std::expected<std::unique_ptr<TextureData>, Error> VulkanRenderer::makeTexture(const Picture &picture, const Sampling &sampling) {
	const auto [width, height] = picture.extent;
	auto made = std::make_unique<VulkanTexture>(*device_);
	VulkanTexture &texture = *made;
	auto image = makeImage(*device_, picture.extent, kColor, VK_SAMPLE_COUNT_1_BIT,
						   VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	auto staging = makeHostBuffer(*device_, picture.rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	if (!image || !staging) {
		return std::unexpected(!image ? image.error() : staging.error());
	}
	texture.image = std::move(*image);
	std::memcpy(staging->mapped, picture.rgba.data(), picture.rgba.size());
	const VkImage handle = texture.image.handle.get();
	auto copied = run([&](VkCommandBuffer commands) -> std::expected<void, Error> {
		transition(commands, handle, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		VkBufferImageCopy region{};
		region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		region.imageExtent = {width, height, 1};
		vkCmdCopyBufferToImage(commands, staging->handle.get(), handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
		transition(commands, handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		return {};
	});
	if (!copied) {
		return std::unexpected(copied.error());
	}

	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = samplerInfo.minFilter = sampling.filter == Filter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	const auto mode = [](bool clamp) { return clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT; };
	samplerInfo.addressModeU = mode(sampling.clampU);
	samplerInfo.addressModeV = mode(sampling.clampV);
	samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VkSampler sampler = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateSampler(device_->get(), &samplerInfo, nullptr, &sampler); r != VK_SUCCESS) {
		return failed("vkCreateSampler", r);
	}
	texture.sampler = SamplerHandle(device_->get(), sampler);
	const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
	VkDescriptorPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	poolInfo.maxSets = 1;
	poolInfo.poolSizeCount = 1;
	poolInfo.pPoolSizes = &size;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorPool(device_->get(), &poolInfo, nullptr, &pool); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorPool", r);
	}
	texture.pool = SetPoolHandle(device_->get(), pool);
	const VkDescriptorSetLayout layout = setLayout_.get();
	VkDescriptorSetAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocate.descriptorPool = pool;
	allocate.descriptorSetCount = 1;
	allocate.pSetLayouts = &layout;
	if (const VkResult r = vkAllocateDescriptorSets(device_->get(), &allocate, &texture.set); r != VK_SUCCESS) {
		return failed("vkAllocateDescriptorSets", r);
	}
	const VkDescriptorImageInfo bound{sampler, texture.image.view.get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
	VkWriteDescriptorSet write{};
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = texture.set;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	write.pImageInfo = &bound;
	vkUpdateDescriptorSets(device_->get(), 1, &write, 0, nullptr);
	return made;
}

std::expected<std::unique_ptr<GeometryData>, Error> VulkanRenderer::makeGeometry(std::span<const std::byte> first, std::span<const std::uint32_t> indices, bool) {
	const auto second = std::as_bytes(indices);
	auto staging = makeHostBuffer(*device_, first.size() + second.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	auto there = makeDeviceBuffer(*device_, first.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
	auto order = makeDeviceBuffer(*device_, second.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
	if (!staging || !there || !order) {
		return std::unexpected(!staging ? staging.error() : !there ? there.error() : order.error());
	}
	std::memcpy(staging->mapped, first.data(), first.size());
	std::memcpy(static_cast<std::byte *>(staging->mapped) + first.size(), second.data(), second.size());
	const auto copied = run([&](VkCommandBuffer commands) -> std::expected<void, Error> {
		const VkBufferCopy one{0, 0, first.size()}, two{first.size(), 0, second.size()};
		vkCmdCopyBuffer(commands, staging->handle.get(), there->handle.get(), 1, &one);
		vkCmdCopyBuffer(commands, staging->handle.get(), order->handle.get(), 1, &two);
		VkMemoryBarrier2 barrier{};
		barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
		barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
		barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		barrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
		barrier.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
		VkDependencyInfo dependency{};
		dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
		dependency.memoryBarrierCount = 1;
		dependency.pMemoryBarriers = &barrier;
		vkCmdPipelineBarrier2(commands, &dependency);
		return {};
	});
	if (!copied) {
		return std::unexpected(copied.error());
	}
	auto made = std::make_unique<VulkanGeometry>(*device_);
	made->vertices = std::move(*there);
	made->indices = std::move(*order);
	return made;
}

std::expected<void, Error> VulkanRenderer::finish(const Scene &scene) {
	device_->settle();
	auto done = run([&](VkCommandBuffer commands) { return record(commands, scene, 0); });
	lap(scene.phases, "wait");
	return done;
}

std::expected<Picture, Error> VulkanRenderer::render(const Scene &scene) {
	Picture picture{extent_, std::vector<std::uint8_t>(std::size_t{extent_.width} * extent_.height * 4)};
	auto readback = makeHostBuffer(*device_, picture.rgba.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
	if (!readback) {
		return std::unexpected(readback.error());
	}
	device_->settle();
	const auto done = run([&](VkCommandBuffer commands) -> std::expected<void, Error> {
		if (auto recorded = record(commands, scene, 0); !recorded) {
			return recorded;
		}
		VkBufferImageCopy region{};
		region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		region.imageExtent = {extent_.width, extent_.height, 1};
		vkCmdCopyImageToBuffer(commands, image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback->handle.get(), 1, &region);
		VkMemoryBarrier2 toHost{};
		toHost.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
		toHost.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
		toHost.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		toHost.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
		toHost.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
		VkDependencyInfo dependency{};
		dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
		dependency.memoryBarrierCount = 1;
		dependency.pMemoryBarriers = &toHost;
		vkCmdPipelineBarrier2(commands, &dependency);
		return {};
	});
	if (!done) {
		return std::unexpected(done.error());
	}
	std::memcpy(picture.rgba.data(), readback->mapped, picture.rgba.size());
	return picture;
}

}  // namespace socom::render
