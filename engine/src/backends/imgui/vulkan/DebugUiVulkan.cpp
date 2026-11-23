#include "DebugUiVulkan.h"

#include "../ImGuiRenderer.h"
#include "VulkanCheck.h"
#include "VulkanCommandList.h"
#include "VulkanDevice.h"

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <volk.h>

#include <array>

namespace kke {

namespace {

// ImGui's Vulkan backend needs its own function pointers when the app uses
// VK_NO_PROTOTYPES (volk). volk has already loaded vkGetInstanceProcAddr
// for this instance, so it answers every lookup.
PFN_vkVoidFunction imguiVulkanLoader(const char* functionName, void* userData) {
    VkInstance instance = *reinterpret_cast<VkInstance*>(userData);
    return vkGetInstanceProcAddr(instance, functionName);
}

class VulkanImGuiRenderer final : public DebugUi::Renderer {
public:
    VulkanImGuiRenderer(VulkanDevice& device, VkRenderPass renderPass, uint32_t imageCount) : m_device(device) {
        // ImGui's Vulkan backend (1.92.8+) binds an image and a sampler apart:
        // one sampled-image set per texture (its font atlas pages, and every
        // ImGui_ImplVulkan_AddTexture) and two sampler sets (linear, nearest).
        constexpr uint32_t kImages = 64;
        static_assert(kImages >= IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE);
        std::array<VkDescriptorPoolSize, 2> poolSizes = {
            VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kImages },
            VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLER, IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE }
        };
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.maxSets = kImages + IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE;
        poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
        poolInfo.pPoolSizes = poolSizes.data();
        VK_CHECK(vkCreateDescriptorPool(device.device(), &poolInfo, nullptr, &m_pool));

        VkInstance instance = device.instance();
        ImGui_ImplVulkan_LoadFunctions(VulkanDevice::kApiVersion, imguiVulkanLoader, reinterpret_cast<void*>(&instance));
        ImGui_ImplVulkan_InitInfo initInfo{};
        initInfo.ApiVersion = VulkanDevice::kApiVersion;
        initInfo.Instance = device.instance();
        initInfo.PhysicalDevice = device.physicalDevice();
        initInfo.Device = device.device();
        initInfo.QueueFamily = device.queueFamilies().graphicsFamily();
        initInfo.Queue = device.graphicsQueue();
        initInfo.DescriptorPool = m_pool;
        initInfo.PipelineInfoMain.RenderPass = renderPass;
        initInfo.MinImageCount = imageCount;
        initInfo.ImageCount = imageCount;
        initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        ImGui_ImplVulkan_Init(&initInfo);
    }
    ~VulkanImGuiRenderer() override {
        ImGui_ImplVulkan_Shutdown();
        if (m_pool) vkDestroyDescriptorPool(m_device.device(), m_pool, nullptr);
    }
    VulkanImGuiRenderer(const VulkanImGuiRenderer&) = delete;
    VulkanImGuiRenderer& operator=(const VulkanImGuiRenderer&) = delete;

    void newFrame() override { ImGui_ImplVulkan_NewFrame(); }
    void draw(ImDrawData* data, rhi::CommandList* list) override {
        if (list) ImGui_ImplVulkan_RenderDrawData(data, rhi::VulkanCommandList::vk(*list));
    }
    // ImGui's Vulkan backend samples with its own sampler since 1.92.8 (linear, clamped).
    uint64_t addTexture(const rhi::TextureRef& texture) override {
        return rhi::VulkanCommandList::toHandle(
            ImGui_ImplVulkan_AddTexture(rhi::VulkanCommandList::fromHandle<VkImageView>(texture.view), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    }
    void removeTexture(uint64_t texture) override { ImGui_ImplVulkan_RemoveTexture(rhi::VulkanCommandList::fromHandle<VkDescriptorSet>(texture)); }

private:
    VulkanDevice& m_device;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
};

} // namespace

std::unique_ptr<DebugUi> makeDebugUi(Window& window, VulkanDevice& device, VkRenderPass renderPass, uint32_t imageCount, bool targetEncoded) {
    return std::make_unique<DebugUi>(window, targetEncoded,
                                     [&] { return std::make_unique<VulkanImGuiRenderer>(device, renderPass, imageCount); });
}

} // namespace kke
