module;
#include <vulkan/vk_enum_string_helper.h>
#include <vulkan/vulkan.h>

export module deckard.vulkan:pipeline;
import std;
import deckard.types;

namespace fs = std::filesystem;

namespace deckard::vulkan
{
	// Format of the depth attachment that is bound to every dynamic rendering pass.
	export inline constexpr VkFormat default_depth_format = VK_FORMAT_D32_SFLOAT;

	export struct pipeline_desc
	{
		VkPrimitiveTopology   topology{VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
		VkCullModeFlags       cull_mode{VK_CULL_MODE_BACK_BIT};
		VkShaderStageFlags    push_stages{0};
		u32                   push_size{0};
		VkDescriptorSetLayout descriptor_set_layout{VK_NULL_HANDLE};
		VkDescriptorSetLayout additional_descriptor_set_layout{VK_NULL_HANDLE};
		bool                  alpha_blend{false};
		bool                  depth_test{false};
		bool                  depth_write{false};
		// Test/write become dynamic state, so one pipeline can draw both depth-tested and overlay
		// geometry without a shader variant.
		bool                  dynamic_depth{false};
		VkCompareOp           depth_compare{VK_COMPARE_OP_LESS};
		// Dynamic rendering requires the pipeline to declare the attachment formats it is used with, even
		// when the pipeline does not read or write depth.
		VkFormat              depth_format{default_depth_format};
	};

	export struct pipeline_state
	{
		VkPipelineLayout layout{VK_NULL_HANDLE};
		VkPipeline       pipeline{VK_NULL_HANDLE};
		VkPipelineCache  cache{VK_NULL_HANDLE};
		fs::path         cache_file{};
	};

	// Configuration for dynamic-rendering graphics pipelines. The defaults match the
	// renderer's existing triangle pipelines; adjust only the state a pipeline needs.
	export struct graphics_shader_stage
	{
		VkShaderStageFlagBits stage{VK_SHADER_STAGE_VERTEX_BIT};
		VkShaderModule        module{VK_NULL_HANDLE};
		std::string           entry_point{"main"};
	};

	export struct graphics_pipeline_config
	{
		std::vector<graphics_shader_stage>             shader_stages;
		std::vector<VkVertexInputBindingDescription>   vertex_bindings;
		std::vector<VkVertexInputAttributeDescription> vertex_attributes;
		std::vector<VkDescriptorSetLayout>             descriptor_set_layouts;
		std::vector<VkPushConstantRange>               push_constant_ranges;

		VkPrimitiveTopology topology{VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
		VkBool32            primitive_restart_enable{VK_FALSE};

		VkBool32        depth_clamp_enable{VK_FALSE};
		VkBool32        rasterizer_discard_enable{VK_FALSE};
		VkPolygonMode   polygon_mode{VK_POLYGON_MODE_FILL};
		VkCullModeFlags cull_mode{VK_CULL_MODE_BACK_BIT};
		VkFrontFace     front_face{VK_FRONT_FACE_CLOCKWISE};
		VkBool32        depth_bias_enable{VK_FALSE};
		f32             depth_bias_constant_factor{0.0f};
		f32             depth_bias_clamp{0.0f};
		f32             depth_bias_slope_factor{0.0f};
		f32             line_width{1.0f};

		VkSampleCountFlagBits rasterization_samples{VK_SAMPLE_COUNT_1_BIT};
		VkBool32              sample_shading_enable{VK_FALSE};
		f32                   min_sample_shading{1.0f};
		VkBool32              alpha_to_coverage_enable{VK_FALSE};
		VkBool32              alpha_to_one_enable{VK_FALSE};

		VkBool32         depth_test_enable{VK_FALSE};
		VkBool32         depth_write_enable{VK_FALSE};
		VkCompareOp      depth_compare_op{VK_COMPARE_OP_LESS};
		VkBool32         depth_bounds_test_enable{VK_FALSE};
		VkBool32         stencil_test_enable{VK_FALSE};
		VkStencilOpState stencil_front{};
		VkStencilOpState stencil_back{};
		f32              min_depth_bounds{0.0f};
		f32              max_depth_bounds{1.0f};
		VkFormat         depth_attachment_format{VK_FORMAT_UNDEFINED};
		VkFormat         stencil_attachment_format{VK_FORMAT_UNDEFINED};

		std::vector<VkFormat>                            color_attachment_formats;
		std::vector<VkPipelineColorBlendAttachmentState> color_blend_attachments{VkPipelineColorBlendAttachmentState{
		  .blendEnable    = VK_FALSE,
		  .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT
							| VK_COLOR_COMPONENT_A_BIT,
		}};
		VkBool32                         logic_op_enable{VK_FALSE};
		VkLogicOp                        logic_op{VK_LOGIC_OP_COPY};
		std::array<f32, 4>               blend_constants{};

		std::vector<VkDynamicState> dynamic_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
		std::vector<VkViewport>     viewports;
		std::vector<VkRect2D>       scissors;
	};

	export class pipeline_creator
	{
	public:
		[[nodiscard]] static std::expected<pipeline_state, std::string> create(
		  VkDevice device, VkShaderModule vertex, VkShaderModule fragment, VkFormat color_format,
		  const graphics_pipeline_config& config = {})
		{
			if (device == VK_NULL_HANDLE)
				return std::unexpected("Vulkan device must be initialized before creating a graphics pipeline");

			if (config.shader_stages.empty() and (vertex == VK_NULL_HANDLE or fragment == VK_NULL_HANDLE))
				return std::unexpected("Graphics pipeline requires valid vertex and fragment shader modules");

			if (config.shader_stages.size() > std::numeric_limits<u32>::max())
				return std::unexpected("Graphics pipeline configuration has too many shader stages");

			std::vector<VkFormat> color_formats = config.color_attachment_formats;
			if (color_formats.empty() and color_format != VK_FORMAT_UNDEFINED)
				color_formats.push_back(color_format);

			if (color_formats.size() != config.color_blend_attachments.size())
				return std::unexpected("Color attachment formats and blend states must have matching counts");

			if (config.descriptor_set_layouts.size() > std::numeric_limits<u32>::max()
				or config.push_constant_ranges.size() > std::numeric_limits<u32>::max()
				or config.vertex_bindings.size() > std::numeric_limits<u32>::max()
				or config.vertex_attributes.size() > std::numeric_limits<u32>::max()
				or config.dynamic_states.size() > std::numeric_limits<u32>::max()
				or config.viewports.size() > std::numeric_limits<u32>::max()
				or config.scissors.size() > std::numeric_limits<u32>::max()
				or color_formats.size() > std::numeric_limits<u32>::max())
				return std::unexpected("Graphics pipeline configuration has too many state entries");

			pipeline_state state{};
			const auto     fail = [&](std::string message)
			{
				destroy(device, state);
				return std::expected<pipeline_state, std::string>{std::unexpected(std::move(message))};
			};

			const VkPipelineCacheCreateInfo cache_info{.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
			if (VkResult result = vkCreatePipelineCache(device, &cache_info, nullptr, &state.cache); result != VK_SUCCESS)
				return fail(std::format("Failed to create pipeline cache: {}", string_VkResult(result)));

			const VkPipelineLayoutCreateInfo layout_info{
			  .sType          = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
			  .setLayoutCount = static_cast<u32>(config.descriptor_set_layouts.size()),
			  .pSetLayouts    = config.descriptor_set_layouts.empty() ? nullptr : config.descriptor_set_layouts.data(),
			  .pushConstantRangeCount = static_cast<u32>(config.push_constant_ranges.size()),
			  .pPushConstantRanges    = config.push_constant_ranges.empty() ? nullptr : config.push_constant_ranges.data(),
			};
			if (VkResult result = vkCreatePipelineLayout(device, &layout_info, nullptr, &state.layout); result != VK_SUCCESS)
				return fail(std::format("Failed to create pipeline layout: {}", string_VkResult(result)));

			std::vector<VkPipelineShaderStageCreateInfo> stages;
			if (config.shader_stages.empty())
			{
				stages = {
				  VkPipelineShaderStageCreateInfo{
					.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
					.stage  = VK_SHADER_STAGE_VERTEX_BIT,
					.module = vertex,
					.pName  = "main",
				  },
				  VkPipelineShaderStageCreateInfo{
					.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
					.stage  = VK_SHADER_STAGE_FRAGMENT_BIT,
					.module = fragment,
					.pName  = "main",
				  },
				};
			}
			else
			{
				stages.reserve(config.shader_stages.size());
				VkShaderStageFlags enabled_stages{0};
				for (const auto& shader_stage : config.shader_stages)
				{
					if (shader_stage.module == VK_NULL_HANDLE or shader_stage.entry_point.empty())
						return fail("Graphics pipeline shader stages require valid modules and entry points");
					if ((enabled_stages & shader_stage.stage) != 0)
						return fail("Graphics pipeline shader stages must not contain duplicate stages");
					enabled_stages |= shader_stage.stage;
					stages.push_back({
					  .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
					  .stage  = shader_stage.stage,
					  .module = shader_stage.module,
					  .pName  = shader_stage.entry_point.c_str(),
					});
				}
				if ((enabled_stages & VK_SHADER_STAGE_VERTEX_BIT) == 0
					or (enabled_stages & VK_SHADER_STAGE_FRAGMENT_BIT) == 0)
					return fail("Graphics pipeline requires vertex and fragment shader stages");
			}

			const VkPipelineVertexInputStateCreateInfo vertex_input{
			  .sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
			  .vertexBindingDescriptionCount   = static_cast<u32>(config.vertex_bindings.size()),
			  .pVertexBindingDescriptions      = config.vertex_bindings.empty() ? nullptr : config.vertex_bindings.data(),
			  .vertexAttributeDescriptionCount = static_cast<u32>(config.vertex_attributes.size()),
			  .pVertexAttributeDescriptions = config.vertex_attributes.empty() ? nullptr : config.vertex_attributes.data(),
			};
			const VkPipelineInputAssemblyStateCreateInfo input_assembly{
			  .sType                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
			  .topology               = config.topology,
			  .primitiveRestartEnable = config.primitive_restart_enable,
			};
			const bool dynamic_viewport = std::ranges::contains(config.dynamic_states, VK_DYNAMIC_STATE_VIEWPORT);
			const bool dynamic_scissor  = std::ranges::contains(config.dynamic_states, VK_DYNAMIC_STATE_SCISSOR);
			if (not dynamic_viewport and config.viewports.empty())
				return fail("A static viewport must be supplied when viewport is not dynamic");
			if (not dynamic_scissor and config.scissors.empty())
				return fail("A static scissor must be supplied when scissor is not dynamic");
			if (not dynamic_viewport and not dynamic_scissor and config.viewports.size() != config.scissors.size())
				return fail("Static viewport and scissor counts must match");
			const VkPipelineViewportStateCreateInfo viewport_state{
			  .sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
			  .viewportCount = dynamic_viewport ? 1u : static_cast<u32>(config.viewports.size()),
			  .pViewports    = dynamic_viewport ? nullptr : config.viewports.data(),
			  .scissorCount  = dynamic_scissor ? 1u : static_cast<u32>(config.scissors.size()),
			  .pScissors     = dynamic_scissor ? nullptr : config.scissors.data(),
			};
			const VkPipelineRasterizationStateCreateInfo rasterization{
			  .sType                   = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
			  .depthClampEnable        = config.depth_clamp_enable,
			  .rasterizerDiscardEnable = config.rasterizer_discard_enable,
			  .polygonMode             = config.polygon_mode,
			  .cullMode                = config.cull_mode,
			  .frontFace               = config.front_face,
			  .depthBiasEnable         = config.depth_bias_enable,
			  .depthBiasConstantFactor = config.depth_bias_constant_factor,
			  .depthBiasClamp          = config.depth_bias_clamp,
			  .depthBiasSlopeFactor    = config.depth_bias_slope_factor,
			  .lineWidth               = config.line_width,
			};
			const VkPipelineMultisampleStateCreateInfo multisample{
			  .sType                 = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
			  .rasterizationSamples  = config.rasterization_samples,
			  .sampleShadingEnable   = config.sample_shading_enable,
			  .minSampleShading      = config.min_sample_shading,
			  .alphaToCoverageEnable = config.alpha_to_coverage_enable,
			  .alphaToOneEnable      = config.alpha_to_one_enable,
			};
			const VkPipelineDepthStencilStateCreateInfo depth_stencil{
			  .sType                 = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
			  .depthTestEnable       = config.depth_test_enable,
			  .depthWriteEnable      = config.depth_write_enable,
			  .depthCompareOp        = config.depth_compare_op,
			  .depthBoundsTestEnable = config.depth_bounds_test_enable,
			  .stencilTestEnable     = config.stencil_test_enable,
			  .front                 = config.stencil_front,
			  .back                  = config.stencil_back,
			  .minDepthBounds        = config.min_depth_bounds,
			  .maxDepthBounds        = config.max_depth_bounds,
			};
			const VkPipelineColorBlendStateCreateInfo blend{
			  .sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
			  .logicOpEnable   = config.logic_op_enable,
			  .logicOp         = config.logic_op,
			  .attachmentCount = static_cast<u32>(config.color_blend_attachments.size()),
			  .pAttachments    = config.color_blend_attachments.empty() ? nullptr : config.color_blend_attachments.data(),
			  .blendConstants
			  = {config.blend_constants[0], config.blend_constants[1], config.blend_constants[2], config.blend_constants[3]},
			};
			const VkPipelineDynamicStateCreateInfo dynamic_state{
			  .sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
			  .dynamicStateCount = static_cast<u32>(config.dynamic_states.size()),
			  .pDynamicStates    = config.dynamic_states.empty() ? nullptr : config.dynamic_states.data(),
			};
			std::vector<VkPipelineCreationFeedback>    stage_feedback(stages.size());
			VkPipelineCreationFeedback                 creation_feedback{};
			const VkPipelineCreationFeedbackCreateInfo feedback{
			  .sType                              = VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO,
			  .pPipelineCreationFeedback          = &creation_feedback,
			  .pipelineStageCreationFeedbackCount = static_cast<u32>(stage_feedback.size()),
			  .pPipelineStageCreationFeedbacks    = stage_feedback.empty() ? nullptr : stage_feedback.data(),
			};
			const VkPipelineRenderingCreateInfo rendering{
			  .sType                   = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
			  .pNext                   = &feedback,
			  .colorAttachmentCount    = static_cast<u32>(color_formats.size()),
			  .pColorAttachmentFormats = color_formats.empty() ? nullptr : color_formats.data(),
			  .depthAttachmentFormat   = config.depth_attachment_format,
			  .stencilAttachmentFormat = config.stencil_attachment_format,
			};
			const VkGraphicsPipelineCreateInfo pipeline_info{
			  .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
			  .pNext               = &rendering,
			  .stageCount          = static_cast<u32>(stages.size()),
			  .pStages             = stages.data(),
			  .pVertexInputState   = &vertex_input,
			  .pInputAssemblyState = &input_assembly,
			  .pViewportState      = &viewport_state,
			  .pRasterizationState = &rasterization,
			  .pMultisampleState   = &multisample,
			  .pDepthStencilState  = &depth_stencil,
			  .pColorBlendState    = &blend,
			  .pDynamicState       = &dynamic_state,
			  .layout              = state.layout,
			  .renderPass          = VK_NULL_HANDLE,
			  .subpass             = 0,
			};

			if (
			  VkResult result = vkCreateGraphicsPipelines(device, state.cache, 1, &pipeline_info, nullptr, &state.pipeline);
			  result != VK_SUCCESS)
				return fail(std::format("Failed to create graphics pipeline: {}", string_VkResult(result)));

			return state;
		}

		[[nodiscard]] static std::expected<pipeline_state, std::string> create(
		  VkDevice device, VkFormat color_format, const graphics_pipeline_config& config)
		{
			return create(device, VK_NULL_HANDLE, VK_NULL_HANDLE, color_format, config);
		}

		static void destroy(VkDevice device, pipeline_state& state) noexcept
		{
			if (device != VK_NULL_HANDLE)
			{
				if (state.pipeline != VK_NULL_HANDLE)
					vkDestroyPipeline(device, state.pipeline, nullptr);
				if (state.layout != VK_NULL_HANDLE)
					vkDestroyPipelineLayout(device, state.layout, nullptr);
				if (state.cache != VK_NULL_HANDLE)
					vkDestroyPipelineCache(device, state.cache, nullptr);
			}
			state = {};
		}
	};
}
