#pragma once

// The graphics API's handle types, named without pulling the API's header into every file that includes Module.h (a game's
// compile unit). On 64-bit targets Vulkan's handles are pointers to incomplete structs, so naming them is a forward declaration;
// anything that calls a Vulkan function includes <volk.h> itself. Elsewhere the real header is used.

#include <cstdint>

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFull
struct VkCommandBuffer_T;
struct VkRenderPass_T;
struct VkDescriptorSet_T;
struct VkDescriptorPool_T;
struct VkDescriptorSetLayout_T;
struct VkPipelineLayout_T;
struct VkDevice_T;
struct VkImage_T;
struct VkImageView_T;
struct VkSampler_T;
struct VkPipeline_T;
struct VkFramebuffer_T;
struct VmaAllocation_T;
struct VkInstance_T;
struct VkSurfaceKHR_T;
using VkCommandBuffer = VkCommandBuffer_T*;
using VkRenderPass = VkRenderPass_T*;
using VkDescriptorSet = VkDescriptorSet_T*;
using VkDescriptorPool = VkDescriptorPool_T*;
using VkDescriptorSetLayout = VkDescriptorSetLayout_T*;
using VkPipelineLayout = VkPipelineLayout_T*;
using VkDevice = VkDevice_T*;
using VkImage = VkImage_T*;
using VkImageView = VkImageView_T*;
using VkSampler = VkSampler_T*;
using VkPipeline = VkPipeline_T*;
using VkFramebuffer = VkFramebuffer_T*;
using VmaAllocation = VmaAllocation_T*;
using VkDeviceSize = uint64_t;
using VkInstance = VkInstance_T*;
using VkSurfaceKHR = VkSurfaceKHR_T*;
using PFN_vkVoidFunction = void (*)();
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction (*)(VkInstance, const char*);
#else
#include <volk.h>
#endif
