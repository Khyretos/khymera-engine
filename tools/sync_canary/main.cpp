// khy_sync_canary: proves whether Vulkan sync validation runs on this machine
// (docs/QUALITY.md "Sync validation", SYNC-VALIDATION steps).
//
// It records one known hazard: two vkCmdFillBuffer calls on the same bytes
// with no barrier between them, a write after write. With sync validation on,
// the validation layer always reports it as SYNC-HAZARD-WRITE-AFTER-WRITE.
// A run that reports nothing means sync validation did not run, so a 0 from
// the engine on that machine proves nothing either.
//
//   khy_sync_canary              the hazard: expect 1 or more (exit 0 when seen)
//   khy_sync_canary --barrier    the same with the barrier: expect 0 (exit 0 when none)
//   khy_sync_canary --force      loads the layer and turns sync validation on from
//                                code (VK_EXT_layer_settings), ignoring the
//                                environment: tells "the layer can't" from
//                                "the settings file wasn't read"
//
// Without --force it uses the same environment as an engine run
// (VK_INSTANCE_LAYERS, VK_LAYER_SETTINGS_PATH), so the report file named in
// vk_layer_settings.txt gets the hazard too. The app also counts what reaches
// it through VK_EXT_debug_utils and prints each hazard's message id.
//
//   khy_sync_canary --gpu-av     task 124: one compute shader write past the end of
//                                a buffer, with GPU-assisted validation turned on from
//                                code (VkValidationFeaturesEXT, as KHY_GPU_AV does in
//                                the engine): expect 1 or more errors (exit 0 when seen)
//   khy_sync_canary --gpu-av --in-range   the same write inside the buffer: expect 0
//
// Exit codes: 0 the expectation held, 1 it did not, 2 no Vulkan (no loader,
// no driver or no device), 3 the app could not count (no VK_EXT_debug_utils).

#include <volk.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";
constexpr VkDeviceSize kBufferBytes = 4096;

struct Counts {
    int hazards = 0;
    int otherErrors = 0;
};

VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                         const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    Counts& counts = *static_cast<Counts*>(user);
    const std::string_view id = (data && data->pMessageIdName) ? data->pMessageIdName : "";
    if (id.find("SYNC-HAZARD") != std::string_view::npos) {
        ++counts.hazards;
        std::printf("  layer reported %.*s\n", static_cast<int>(id.size()), id.data());
    } else if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0) {
        ++counts.otherErrors;
        std::printf("  layer error %.*s: %s\n", static_cast<int>(id.size()), id.data(), (data && data->pMessage) ? data->pMessage : "");
    }
    return VK_FALSE;
}

bool hasInstanceExtension(const char* name) {
    uint32_t n = 0;
    if (vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr) != VK_SUCCESS) return false;
    std::vector<VkExtensionProperties> all(n);
    if (vkEnumerateInstanceExtensionProperties(nullptr, &n, all.data()) != VK_SUCCESS) return false;
    for (const VkExtensionProperties& e : all)
        if (std::strcmp(e.extensionName, name) == 0) return true;
    return false;
}

// The validation layer's version, or 0 when it isn't installed.
uint32_t validationLayerVersion() {
    uint32_t n = 0;
    if (vkEnumerateInstanceLayerProperties(&n, nullptr) != VK_SUCCESS) return 0;
    std::vector<VkLayerProperties> all(n);
    if (vkEnumerateInstanceLayerProperties(&n, all.data()) != VK_SUCCESS) return 0;
    for (const VkLayerProperties& l : all)
        if (std::strcmp(l.layerName, kValidationLayer) == 0) return l.specVersion;
    return 0;
}

// Everything the run makes, destroyed in reverse in one place whatever step failed.
struct Run {
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;

    Run() = default;
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;
    Run(Run&&) = delete;
    Run& operator=(Run&&) = delete;
    ~Run() {
        if (device) {
            vkDeviceWaitIdle(device);
            if (fence) vkDestroyFence(device, fence, nullptr);
            if (pool) vkDestroyCommandPool(device, pool, nullptr);
            if (buffer) vkDestroyBuffer(device, buffer, nullptr);
            if (memory) vkFreeMemory(device, memory, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (messenger) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }
};

int fail(const char* what, VkResult r) {
    std::printf("sync canary: %s failed (VkResult %d)\n", what, static_cast<int>(r));
    return 2;
}

// --gpu-av: oob_write.comp as SPIR-V words (compiled by the build).
const uint32_t kOobWrite[] = {
#include "oob_write.comp.inc"
};
constexpr uint32_t kGpuAvValues = 64; // oob_write.comp's buffer

// Everything the GPU-assisted canary makes, destroyed in reverse in one place.
struct GpuAvRun {
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkShaderModule shader = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorPool descriptors = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;

    GpuAvRun() = default;
    GpuAvRun(const GpuAvRun&) = delete;
    GpuAvRun& operator=(const GpuAvRun&) = delete;
    GpuAvRun(GpuAvRun&&) = delete;
    GpuAvRun& operator=(GpuAvRun&&) = delete;
    ~GpuAvRun() {
        if (device) {
            vkDeviceWaitIdle(device);
            if (fence) vkDestroyFence(device, fence, nullptr);
            if (pool) vkDestroyCommandPool(device, pool, nullptr);
            if (descriptors) vkDestroyDescriptorPool(device, descriptors, nullptr);
            if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
            if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
            if (setLayout) vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
            if (shader) vkDestroyShaderModule(device, shader, nullptr);
            if (buffer) vkDestroyBuffer(device, buffer, nullptr);
            if (memory) vkFreeMemory(device, memory, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (messenger) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }
};

// The GPU-assisted canary (--gpu-av): one dispatch of oob_write.comp, writing
// at index kGpuAvValues (one past the end) or, with inRange, at 0.
int gpuAvCanary(bool inRange) {
    if (!validationLayerVersion()) {
        std::printf("gpu-av canary: needs the validation layer installed\n");
        return 2;
    }
    if (!hasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
        std::printf("gpu-av canary: no VK_EXT_debug_utils, so the app can't count\n");
        return 3;
    }
    Counts counts;
    GpuAvRun run;
    const VkValidationFeatureEnableEXT features[] = { VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT,
                                                      VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_RESERVE_BINDING_SLOT_EXT };
    VkValidationFeaturesEXT validation{};
    validation.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
    validation.enabledValidationFeatureCount = 2;
    validation.pEnabledValidationFeatures = features;
    const char* extensions[] = { VK_EXT_DEBUG_UTILS_EXTENSION_NAME };
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "khy_sync_canary";
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pNext = &validation;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 1;
    ici.ppEnabledExtensionNames = extensions;
    ici.enabledLayerCount = 1;
    ici.ppEnabledLayerNames = &kValidationLayer;
    if (const VkResult r = vkCreateInstance(&ici, nullptr, &run.instance); r != VK_SUCCESS) return fail("vkCreateInstance", r);
    volkLoadInstance(run.instance);
    VkDebugUtilsMessengerCreateInfoEXT mci{};
    mci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    mci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    mci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
    mci.pfnUserCallback = onMessage;
    mci.pUserData = &counts;
    if (const VkResult r = vkCreateDebugUtilsMessengerEXT(run.instance, &mci, nullptr, &run.messenger); r != VK_SUCCESS)
        return fail("vkCreateDebugUtilsMessengerEXT", r);

    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(run.instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        std::printf("gpu-av canary: no Vulkan device\n");
        return 2;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(run.instance, &gpuCount, gpus.data());
    VkPhysicalDevice gpu = gpus[0];
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    std::printf("device: %s\n", props.deviceName);
    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, families.data());
    uint32_t family = familyCount;
    for (uint32_t i = 0; i < familyCount && family == familyCount; ++i)
        if (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT) family = i;
    if (family == familyCount) {
        std::printf("gpu-av canary: the device has no compute queue\n");
        return 2;
    }
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    if (const VkResult r = vkCreateDevice(gpu, &dci, nullptr, &run.device); r != VK_SUCCESS) return fail("vkCreateDevice", r);
    volkLoadDevice(run.device);
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(run.device, family, 0, &queue);

    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = kGpuAvValues * sizeof(uint32_t);
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (const VkResult r = vkCreateBuffer(run.device, &bci, nullptr, &run.buffer); r != VK_SUCCESS) return fail("vkCreateBuffer", r);
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(run.device, run.buffer, &req);
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
    uint32_t type = mem.memoryTypeCount;
    for (uint32_t i = 0; i < mem.memoryTypeCount && type == mem.memoryTypeCount; ++i)
        if (req.memoryTypeBits & (1u << i)) type = i;
    if (type == mem.memoryTypeCount) {
        std::printf("gpu-av canary: no memory type fits the buffer\n");
        return 2;
    }
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = type;
    if (const VkResult r = vkAllocateMemory(run.device, &mai, nullptr, &run.memory); r != VK_SUCCESS) return fail("vkAllocateMemory", r);
    if (const VkResult r = vkBindBufferMemory(run.device, run.buffer, run.memory, 0); r != VK_SUCCESS) return fail("vkBindBufferMemory", r);

    VkShaderModuleCreateInfo smci{};
    smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = sizeof(kOobWrite);
    smci.pCode = kOobWrite;
    if (const VkResult r = vkCreateShaderModule(run.device, &smci, nullptr, &run.shader); r != VK_SUCCESS) return fail("vkCreateShaderModule", r);
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo slci{};
    slci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    slci.bindingCount = 1;
    slci.pBindings = &binding;
    if (const VkResult r = vkCreateDescriptorSetLayout(run.device, &slci, nullptr, &run.setLayout); r != VK_SUCCESS)
        return fail("vkCreateDescriptorSetLayout", r);
    const VkPushConstantRange push{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t) };
    VkPipelineLayoutCreateInfo plci{};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &run.setLayout;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &push;
    if (const VkResult r = vkCreatePipelineLayout(run.device, &plci, nullptr, &run.layout); r != VK_SUCCESS) return fail("vkCreatePipelineLayout", r);
    VkComputePipelineCreateInfo cpci{};
    cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cpci.stage.module = run.shader;
    cpci.stage.pName = "main";
    cpci.layout = run.layout;
    if (const VkResult r = vkCreateComputePipelines(run.device, VK_NULL_HANDLE, 1, &cpci, nullptr, &run.pipeline); r != VK_SUCCESS)
        return fail("vkCreateComputePipelines", r);
    const VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 };
    VkDescriptorPoolCreateInfo dpci{};
    dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = 1;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes = &poolSize;
    if (const VkResult r = vkCreateDescriptorPool(run.device, &dpci, nullptr, &run.descriptors); r != VK_SUCCESS) return fail("vkCreateDescriptorPool", r);
    VkDescriptorSetAllocateInfo dsai{};
    dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = run.descriptors;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &run.setLayout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (const VkResult r = vkAllocateDescriptorSets(run.device, &dsai, &set); r != VK_SUCCESS) return fail("vkAllocateDescriptorSets", r);
    const VkDescriptorBufferInfo bufferInfo{ run.buffer, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo = &bufferInfo;
    vkUpdateDescriptorSets(run.device, 1, &write, 0, nullptr);

    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.queueFamilyIndex = family;
    if (const VkResult r = vkCreateCommandPool(run.device, &pci, nullptr, &run.pool); r != VK_SUCCESS) return fail("vkCreateCommandPool", r);
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = run.pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (const VkResult r = vkAllocateCommandBuffers(run.device, &cai, &cmd); r != VK_SUCCESS) return fail("vkAllocateCommandBuffers", r);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &begin);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, run.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, run.layout, 0, 1, &set, 0, nullptr);
    const uint32_t index = inRange ? 0u : kGpuAvValues; // one past the end
    vkCmdPushConstants(cmd, run.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(index), &index);
    vkCmdDispatch(cmd, 1, 1, 1);
    vkEndCommandBuffer(cmd);
    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (const VkResult r = vkCreateFence(run.device, &fci, nullptr, &run.fence); r != VK_SUCCESS) return fail("vkCreateFence", r);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    if (const VkResult r = vkQueueSubmit(queue, 1, &submit, run.fence); r != VK_SUCCESS) return fail("vkQueueSubmit", r);
    if (const VkResult r = vkWaitForFences(run.device, 1, &run.fence, VK_TRUE, UINT64_MAX); r != VK_SUCCESS) return fail("vkWaitForFences", r);
    vkDeviceWaitIdle(run.device); // the layer reads its results back at the fence

    std::printf("gpu-av canary (%s): %d validation errors reached the app\n", inRange ? "write inside the buffer" : "write past its end",
                counts.otherErrors);
    const bool ok = inRange ? counts.otherErrors == 0 : counts.otherErrors > 0;
    if (ok)
        std::printf("%s\n", inRange ? "OK: no error for a write inside the buffer" : "OK: GPU-assisted validation runs here");
    else if (inRange)
        std::printf("NOT OK: an error for a write inside the buffer\n");
    else
        std::printf("NOT OK: the write past the end was not reported, so GPU-assisted validation did not run here\n");
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    bool barrier = false, force = false, gpuAv = false, inRange = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--barrier") barrier = true;
        else if (a == "--force") force = true;
        else if (a == "--gpu-av") gpuAv = true;
        else if (a == "--in-range") inRange = true;
        else {
            std::printf("usage: khy_sync_canary [--barrier] [--force] | --gpu-av [--in-range]\n");
            return 2;
        }
    }

    if (volkInitialize() != VK_SUCCESS) {
        std::printf("sync canary: no Vulkan loader on this machine\n");
        return 2;
    }
    if (gpuAv) return gpuAvCanary(inRange);
    const uint32_t layerVersion = validationLayerVersion();
    if (layerVersion)
        std::printf("validation layer installed: %u.%u.%u\n", VK_API_VERSION_MAJOR(layerVersion), VK_API_VERSION_MINOR(layerVersion),
                    VK_API_VERSION_PATCH(layerVersion));
    else
        std::printf("validation layer: not installed\n");
    if (force && !layerVersion) {
        std::printf("sync canary: --force needs the validation layer installed\n");
        return 2;
    }

    Counts counts;
    Run run;
    const bool canCount = hasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    std::vector<const char*> extensions;
    if (canCount) extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    const VkBool32 on = VK_TRUE;
    const VkLayerSettingEXT setting{ kValidationLayer, "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &on };
    const VkLayerSettingsCreateInfoEXT settings{ VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT, nullptr, 1, &setting };

    VkApplicationInfo app{};

    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "khy_sync_canary";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    ici.ppEnabledExtensionNames = extensions.data();
    if (force) {
        ici.pNext = &settings;
        ici.enabledLayerCount = 1;
        ici.ppEnabledLayerNames = &kValidationLayer;
    }
    if (const VkResult r = vkCreateInstance(&ici, nullptr, &run.instance); r != VK_SUCCESS) return fail("vkCreateInstance", r);
    volkLoadInstance(run.instance);

    if (canCount) {
        VkDebugUtilsMessengerCreateInfoEXT mci{};
        mci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        mci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
        mci.pfnUserCallback = onMessage;
        mci.pUserData = &counts;
        if (const VkResult r = vkCreateDebugUtilsMessengerEXT(run.instance, &mci, nullptr, &run.messenger); r != VK_SUCCESS)
            return fail("vkCreateDebugUtilsMessengerEXT", r);
    }

    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(run.instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        std::printf("sync canary: no Vulkan device (is the driver's ICD file there?)\n");
        return 2;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(run.instance, &gpuCount, gpus.data());
    VkPhysicalDevice gpu = gpus[0]; // a handle: const would make the pointer const, not the device
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    std::printf("device: %s\n", props.deviceName);

    // Any queue family copies: graphics and compute imply transfer.
    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, families.data());
    uint32_t family = familyCount;
    for (uint32_t i = 0; i < familyCount && family == familyCount; ++i)
        if (families[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT)) family = i;
    if (family == familyCount) {
        std::printf("sync canary: the device has no queue that copies\n");
        return 2;
    }

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    if (const VkResult r = vkCreateDevice(gpu, &dci, nullptr, &run.device); r != VK_SUCCESS) return fail("vkCreateDevice", r);
    volkLoadDevice(run.device);
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(run.device, family, 0, &queue);

    VkBufferCreateInfo bci{};

    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = kBufferBytes;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (const VkResult r = vkCreateBuffer(run.device, &bci, nullptr, &run.buffer); r != VK_SUCCESS) return fail("vkCreateBuffer", r);
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(run.device, run.buffer, &req);
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
    uint32_t type = mem.memoryTypeCount;
    for (uint32_t i = 0; i < mem.memoryTypeCount && type == mem.memoryTypeCount; ++i)
        if (req.memoryTypeBits & (1u << i)) type = i;
    if (type == mem.memoryTypeCount) {
        std::printf("sync canary: no memory type fits the buffer\n");
        return 2;
    }
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = type;
    if (const VkResult r = vkAllocateMemory(run.device, &mai, nullptr, &run.memory); r != VK_SUCCESS) return fail("vkAllocateMemory", r);
    if (const VkResult r = vkBindBufferMemory(run.device, run.buffer, run.memory, 0); r != VK_SUCCESS) return fail("vkBindBufferMemory", r);

    VkCommandPoolCreateInfo pci{};

    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.queueFamilyIndex = family;
    if (const VkResult r = vkCreateCommandPool(run.device, &pci, nullptr, &run.pool); r != VK_SUCCESS) return fail("vkCreateCommandPool", r);
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = run.pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (const VkResult r = vkAllocateCommandBuffers(run.device, &cai, &cmd); r != VK_SUCCESS) return fail("vkAllocateCommandBuffers", r);

    VkCommandBufferBeginInfo begin{};

    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &begin);
    vkCmdFillBuffer(cmd, run.buffer, 0, kBufferBytes, 0x11111111u);
    if (barrier) {
        VkMemoryBarrier mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    }
    vkCmdFillBuffer(cmd, run.buffer, 0, kBufferBytes, 0x22222222u); // the write after write, unless the barrier is there
    vkEndCommandBuffer(cmd);

    VkFenceCreateInfo fci{};

    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (const VkResult r = vkCreateFence(run.device, &fci, nullptr, &run.fence); r != VK_SUCCESS) return fail("vkCreateFence", r);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    if (const VkResult r = vkQueueSubmit(queue, 1, &submit, run.fence); r != VK_SUCCESS) return fail("vkQueueSubmit", r);
    if (const VkResult r = vkWaitForFences(run.device, 1, &run.fence, VK_TRUE, UINT64_MAX); r != VK_SUCCESS) return fail("vkWaitForFences", r);

    if (!canCount) {
        std::printf("sync canary: no VK_EXT_debug_utils, so the app can't count; look in the layer's report file\n");
        return 3;
    }
    std::printf("sync canary (%s%s): %d SYNC-HAZARD, %d other validation errors reached the app\n", barrier ? "with the barrier" : "no barrier",
                force ? ", forced on from code" : "", counts.hazards, counts.otherErrors);
    const bool ok = barrier ? counts.hazards == 0 : counts.hazards > 0;
    if (ok)
        std::printf("%s\n", barrier ? "OK: no hazard with the barrier" : "OK: sync validation runs here");
    else if (barrier)
        std::printf("NOT OK: a hazard even with the barrier\n");
    else
        std::printf("NOT OK: no hazard reported, so sync validation did not run (layer not loaded, or validate_sync not on)\n");
    return ok ? 0 : 1;
}
