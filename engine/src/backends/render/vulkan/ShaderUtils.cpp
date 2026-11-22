#include "ShaderUtils.h"
#include "VulkanDevice.h"
#include "VulkanCheck.h"

#include <fstream>
#include <stdexcept>
#include <vector>

namespace kke {

VkShaderModule loadShaderModule(VulkanDevice& device, const std::string& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("failed to open shader file: " + path);
    }

    size_t fileSize = static_cast<size_t>(file.tellg());
    std::vector<char> buffer(fileSize);
    file.seekg(0);
    file.read(buffer.data(), static_cast<std::streamsize>(fileSize));
    file.close();

    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = buffer.size();
    createInfo.pCode = reinterpret_cast<const uint32_t*>(buffer.data());

    VkShaderModule module;
    VK_CHECK(vkCreateShaderModule(device.device(), &createInfo, nullptr, &module));
    return module;
}

} // namespace kke
