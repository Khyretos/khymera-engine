#pragma once

#include "Buffer.h"
#include "khy/rhi/Device.h"
#include "VulkanCommandList.h"

#include <volk.h>
#include <vk_mem_alloc.h>

#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {
class Texture;
class VulkanDevice;
}

namespace khy::rhi {

// A Device buffer on Vulkan: a khy::Buffer (VMA) underneath.
class VulkanBuffer final : public Buffer {
public:
    VulkanBuffer(khy::Buffer buffer, uint64_t size) : m_buffer(std::move(buffer)), m_size(size) {}
    ~VulkanBuffer() override; // the Vulkan buffer goes to the device's deferred list: a frame in flight may still read it (R55)
    VulkanBuffer(const VulkanBuffer&) = delete;
    VulkanBuffer& operator=(const VulkanBuffer&) = delete;
    BufferRef ref() const override { return VulkanCommandList::buffer(m_buffer.handle()); }
    uint64_t size() const override { return m_size; }
    void upload(const void* data, uint64_t bytes, uint64_t offset = 0) override { m_buffer.uploadAt(offset, data, bytes); }
    void download(void* out, uint64_t bytes, uint64_t offset = 0) const override { m_buffer.downloadAt(offset, out, bytes); }
    const void* mapRead(uint64_t bytes) const override { return m_buffer.mapRead(bytes); }
    void unmapRead() const override { m_buffer.unmapRead(); }
    uint64_t gpuAddress() const override { return m_address; }
    void setAddress(uint64_t address) { m_address = address; }

    // For the Vulkan-only code still beside it (descriptor writes, compute, ray tracing).
    khy::Buffer& vk() { return m_buffer; }
    static VkBuffer handle(const Buffer& buffer) { return VulkanCommandList::fromHandle<VkBuffer>(buffer.ref().handle); }
    static VkDeviceAddress deviceAddress(Buffer& buffer) { return static_cast<VulkanBuffer&>(buffer).m_buffer.deviceAddress(); }

private:
    khy::Buffer m_buffer;
    uint64_t m_size;
    uint64_t m_address = 0;
};

// A bind group layout on Vulkan: a VkDescriptorSetLayout (what pipelines are made with).
class VulkanBindGroupLayout final : public BindGroupLayout {
public:
    VulkanBindGroupLayout(VkDevice device, std::span<const BindingLayout> bindings);
    ~VulkanBindGroupLayout() override;
    VulkanBindGroupLayout(const VulkanBindGroupLayout&) = delete;
    VulkanBindGroupLayout& operator=(const VulkanBindGroupLayout&) = delete;
    // The Vulkan layout.
    VkDescriptorSetLayout vk() const { return m_layout; }
    // The Vulkan layout of a layout.
    static VkDescriptorSetLayout vk(const BindGroupLayout& layout) { return static_cast<const VulkanBindGroupLayout&>(layout).m_layout; }
    // The binding's type (Texture when the layout has no such binding).
    BindingType type(uint32_t binding) const;
    // A layout that stands for a VkDescriptorSetLayout some module made itself (until it moves to the device):
    // the VkDescriptorSetLayout is not destroyed with it.
    static std::unique_ptr<VulkanBindGroupLayout> borrowed(VkDescriptorSetLayout layout);

private:
    explicit VulkanBindGroupLayout(VkDescriptorSetLayout borrowed);
    VkDevice m_device = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_layout = VK_NULL_HANDLE;
    bool m_owned = true;
    std::vector<BindingLayout> m_bindings;
};

// A shader on Vulkan: a VkShaderModule.
class VulkanShaderModule final : public ShaderModule {
public:
    VulkanShaderModule(VkDevice device, std::span<const uint32_t> spirv);
    ~VulkanShaderModule() override;
    VulkanShaderModule(const VulkanShaderModule&) = delete;
    VulkanShaderModule& operator=(const VulkanShaderModule&) = delete;
    // The Vulkan shader module.
    VkShaderModule vk() const { return m_module; }
    // The Vulkan shader module of a module.
    static VkShaderModule vk(const ShaderModule& module) { return static_cast<const VulkanShaderModule&>(module).m_module; }

private:
    VkDevice m_device;
    VkShaderModule m_module = VK_NULL_HANDLE;
};

// A graphics pipeline on Vulkan: a VkPipeline with its VkPipelineLayout.
class VulkanGraphicsPipeline final : public GraphicsPipeline {
public:
    VulkanGraphicsPipeline(VkDevice device, VkPipeline pipeline, VkPipelineLayout layout, VulkanDevice* owner = nullptr)
        : m_device(device), m_pipeline(pipeline), m_layout(layout), m_owner(owner) {}
    ~VulkanGraphicsPipeline() override;
    VulkanGraphicsPipeline(const VulkanGraphicsPipeline&) = delete;
    VulkanGraphicsPipeline& operator=(const VulkanGraphicsPipeline&) = delete;
    // The Vulkan pipeline.
    VkPipeline pipeline() const { return m_pipeline; }
    // The Vulkan pipeline layout.
    VkPipelineLayout layout() const { return m_layout; }

private:
    VkDevice m_device;
    VkPipeline m_pipeline;
    VkPipelineLayout m_layout;
    VulkanDevice* m_owner; // when set, the pipeline goes to its deferred list instead of being destroyed under a frame in flight (G72)
};

// A Device texture on Vulkan: an image with its view and sampler.
class VulkanTexture final : public Texture {
public:
    VulkanTexture(khy::VulkanDevice& device, const TextureDesc& desc, const void* pixels);
    // The upload recorded into `record` (a frame's commands, outside a render pass) instead of waited
    // for: no stall. `staging` gets the pixels' buffer, to keep (Renderer::retire) until that frame is done.
    VulkanTexture(khy::VulkanDevice& device, const TextureDesc& desc, const void* pixels, VkCommandBuffer record, std::unique_ptr<khy::Buffer>& staging);
    ~VulkanTexture() override;
    VulkanTexture(const VulkanTexture&) = delete;
    VulkanTexture& operator=(const VulkanTexture&) = delete;
    TextureRef ref() const override { return { VulkanCommandList::toHandle(m_view), VulkanCommandList::toHandle(m_sampler) }; }
    // The Vulkan image view.
    VkImageView view() const { return m_view; }
    // The Vulkan sampler.
    VkSampler sampler() const { return m_sampler; }
    // The image view and sampler of an rhi::Texture made on Vulkan.
    static VkImageView view(const Texture& t) { return static_cast<const VulkanTexture&>(t).m_view; }
    static VkSampler sampler(const Texture& t) { return static_cast<const VulkanTexture&>(t).m_sampler; }
    // Bytes of all of desc's levels.
    static size_t byteSize(const TextureDesc& desc);

private:
    void create(const TextureDesc& desc, const void* pixels, VkCommandBuffer record, std::unique_ptr<khy::Buffer>* stagingOut);

    khy::VulkanDevice& m_device;
    VkImage m_image = VK_NULL_HANDLE;
    VmaAllocation m_allocation = VK_NULL_HANDLE;
    VkImageView m_view = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
    uint64_t m_uploadTicket = 0; // its upload on khy::UploadQueue (task 217b): the destructor waits for that one only
};

// A compute pipeline on Vulkan: a VkPipeline with its VkPipelineLayout.
class VulkanComputePipeline final : public ComputePipeline {
public:
    VulkanComputePipeline(VkDevice device, VkPipeline pipeline, VkPipelineLayout layout, VulkanDevice* owner = nullptr)
        : m_device(device), m_pipeline(pipeline), m_layout(layout), m_owner(owner) {}
    ~VulkanComputePipeline() override;
    VulkanComputePipeline(const VulkanComputePipeline&) = delete;
    VulkanComputePipeline& operator=(const VulkanComputePipeline&) = delete;
    VkPipeline pipeline() const { return m_pipeline; }
    VkPipelineLayout layout() const { return m_layout; }
    static const VulkanComputePipeline& of(const ComputePipeline& p) { return static_cast<const VulkanComputePipeline&>(p); }

private:
    VkDevice m_device;
    VkPipeline m_pipeline;
    VkPipelineLayout m_layout;
    VulkanDevice* m_owner; // as for the graphics pipeline
};

// A job on Vulkan: its own command pool, command buffer and fence on one queue.
class VulkanGpuJob final : public GpuJob {
public:
    VulkanGpuJob(VkDevice device, VkQueue queue, uint32_t family);
    ~VulkanGpuJob() override;
    VulkanGpuJob(const VulkanGpuJob&) = delete;
    VulkanGpuJob& operator=(const VulkanGpuJob&) = delete;
    CommandList& begin() override;
    void submit() override;
    bool wait(uint64_t timeoutNs = UINT64_MAX) override;

private:
    VkDevice m_device;
    VkQueue m_queue;
    VkCommandPool m_pool = VK_NULL_HANDLE;
    VkCommandBuffer m_cmd = VK_NULL_HANDLE;
    VkFence m_fence = VK_NULL_HANDLE;
    VulkanCommandList m_list;
};

// The Device on Vulkan.
class VulkanGpuDevice final : public Device {
public:
    explicit VulkanGpuDevice(khy::VulkanDevice& device) : m_device(device) {}
    ~VulkanGpuDevice() override;
    VulkanGpuDevice(const VulkanGpuDevice&) = delete;
    VulkanGpuDevice& operator=(const VulkanGpuDevice&) = delete;
    std::unique_ptr<Buffer> createBuffer(const BufferDesc& desc, const void* initial = nullptr) override {
        return createBuffer(desc, initial, 0);
    }
    std::unique_ptr<BindGroupLayout> createBindGroupLayout(std::span<const BindingLayout> bindings) override;
    BindGroup createBindGroup(const BindGroupLayout& layout) override;
    void writeBindGroup(BindGroup group, const BindGroupLayout& layout, std::span<const BindingWrite> writes) override;
    void releaseBindGroup(BindGroup group) override;
    std::unique_ptr<Texture> createTexture(const TextureDesc& desc, const void* pixels) override;
    using Device::createTexture;
    std::unique_ptr<Texture> createTexture(const TextureDesc& desc, const void* pixels, CommandList& record,
                                           std::unique_ptr<Buffer>& staging) override;
    bool bc7Supported() const override;
    bool astcSupported() const override;
    std::unique_ptr<ShaderModule> createShaderModule(std::span<const uint32_t> spirv) override;
    std::unique_ptr<GraphicsPipeline> createGraphicsPipeline(const GraphicsPipelineDesc& desc) override;
    std::unique_ptr<ComputePipeline> createComputePipeline(const ComputePipelineDesc& desc) override;
    uint32_t passSamples(RenderPassRef pass) const override;
    uint32_t maxPushConstantBytes() const override;
    std::unique_ptr<Sampler> createSampler(const SamplerDesc& desc) override;
    void waitIdle(std::source_location where = std::source_location::current()) override;
    std::unique_ptr<GpuJob> createJob(Queue queue) override;
    bool softwareGpu() const override;
    bool multiDrawIndirect() const override;
    std::string name() const override;
    double usedMemoryMb() const override;
    void collectUploads() override;
    void savePipelineCache() override;
    PipelineStats pipelineStats() const override;
    // A texture as a binding sees it.
    static TextureRef texture(const khy::Texture& texture);
    static VkDescriptorSet set(BindGroup group) { return VulkanCommandList::fromHandle<VkDescriptorSet>(group.handle); }
    // With Vulkan usage bits the RHI does not name (ray-traced geometry, compute writes).
    std::unique_ptr<Buffer> createBuffer(const BufferDesc& desc, const void* initial, VkBufferUsageFlags extra);
    static VkBufferUsageFlags usageFlags(uint32_t usage);

private:
    khy::VulkanDevice& m_device;
    std::vector<VkDescriptorPool> m_pools; // bind groups come from the last; a full one gets a successor
    std::unordered_map<uint64_t, VkDescriptorPool> m_poolOf; // each live group's pool, to give it back
    std::shared_ptr<bool> m_poolsAlive = std::make_shared<bool>(true); // a group given back late looks here: its pool may be gone
};

} // namespace khy::rhi
