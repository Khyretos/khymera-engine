#include "kke/Branding.h"
#include "Xr.h"

#include "kke/Log.h"
#include "VulkanDevice.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

#if KKE_ENABLE_XR
#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#endif

namespace kke {

namespace xr {

namespace {
int g_requested = -1; // -1 = the game didn't say
} // namespace

void request(bool on) { g_requested = on ? 1 : 0; }

bool wanted() {
    // A player's choice like the VRAM budget: read in shipped games too.
    if (const char* env = std::getenv("KKE_XR"); env && *env) return env[0] != '0';
    return g_requested == 1;
}

glm::mat4 eyeProjection(const Fov& fov, float nearPlane, float farPlane) {
    glm::mat4 p = glm::frustum(nearPlane * std::tan(fov.left), nearPlane * std::tan(fov.right), nearPlane * std::tan(fov.down),
                               nearPlane * std::tan(fov.up), nearPlane, farPlane);
    // Vulkan's y points down: flip the whole row (an asymmetric frustum has an offset in it too).
    for (int c = 0; c < 4; ++c) p[c][1] = -p[c][1];
    return p;
}

glm::mat4 rigTransform(const glm::vec3& cameraPosition, const glm::vec3& cameraTarget) {
    glm::vec3 forward = cameraTarget - cameraPosition;
    forward.y = 0.0f;
    float yaw = 0.0f; // facing -Z
    if (glm::dot(forward, forward) > 1e-12f) yaw = std::atan2(-forward.x, -forward.z);
    return glm::rotate(glm::translate(glm::mat4(1.0f), cameraPosition), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
}

Pose worldPose(const glm::mat4& rig, const Pose& tracked) {
    Pose w;
    w.position = glm::vec3(rig * glm::vec4(tracked.position, 1.0f));
    w.orientation = glm::normalize(glm::quat_cast(glm::mat3(rig)) * tracked.orientation);
    return w;
}

glm::mat4 eyeViewMatrix(const Pose& world) {
    const glm::mat4 m = glm::translate(glm::mat4(1.0f), world.position) * glm::mat4_cast(world.orientation);
    return glm::inverse(m);
}

float coveringFovDegrees(const Fov& fov) {
    const float half = std::max(std::fabs(fov.up), std::fabs(fov.down));
    return glm::degrees(2.0f * half);
}

float pinchStrength(const TrackedHand& h) {
    if (!h.tracked) return 0.0f;
    const size_t thumb = static_cast<size_t>(HandJoint::ThumbTip), index = static_cast<size_t>(HandJoint::IndexTip);
    const float gap = glm::length(h.joints[thumb].position - h.joints[index].position) - h.radius[thumb] - h.radius[index];
    return std::clamp((0.04f - gap) / 0.03f, 0.0f, 1.0f);
}

void followHead(PanelFollow& f, const Pose& head, float lag, float rate) {
    glm::vec3 forward = head.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    forward.y = 0.0f;
    // Straight up or down has no heading: keep the panel's.
    const float yaw = glm::dot(forward, forward) > 1e-6f ? std::atan2(-forward.x, -forward.z) : f.yaw;
    if (!f.placed) {
        f = PanelFollow{ true, false, yaw, head.position };
        return;
    }
    float delta = std::remainder(yaw - f.yaw, 2.0f * glm::pi<float>()); // the short way round
    if (std::fabs(delta) > lag || glm::length(head.position - f.head) > 0.5f) f.moving = true;
    if (!f.moving) return;
    f.yaw += delta * rate;
    f.head += (head.position - f.head) * rate;
    delta = std::remainder(yaw - f.yaw, 2.0f * glm::pi<float>());
    if (std::fabs(delta) < 0.02f && glm::length(head.position - f.head) < 0.02f) f.moving = false;
}

Pose panelPose(const PanelFollow& f, float distance) {
    Pose p;
    p.orientation = glm::angleAxis(f.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    p.position = f.head + p.orientation * glm::vec3(0.0f, 0.0f, -distance);
    return p;
}

} // namespace xr

#if KKE_ENABLE_XR

namespace {

// An OpenXR or Vulkan struct with its type set and everything else zero.
template <typename T>
T made(XrStructureType type) {
    T v{};
    v.type = type;
    return v;
}
template <typename T>
T vkMade(VkStructureType type) {
    T v{};
    v.sType = type;
    return v;
}

const char* resultName(XrResult r) {
    switch (r) {
    case XR_SUCCESS: return "XR_SUCCESS";
    case XR_ERROR_RUNTIME_UNAVAILABLE: return "XR_ERROR_RUNTIME_UNAVAILABLE (no OpenXR runtime installed or active)";
    case XR_ERROR_RUNTIME_FAILURE: return "XR_ERROR_RUNTIME_FAILURE";
    case XR_ERROR_FORM_FACTOR_UNAVAILABLE: return "XR_ERROR_FORM_FACTOR_UNAVAILABLE (no headset connected)";
    case XR_ERROR_EXTENSION_NOT_PRESENT: return "XR_ERROR_EXTENSION_NOT_PRESENT (the runtime has no Vulkan support)";
    case XR_ERROR_GRAPHICS_DEVICE_INVALID: return "XR_ERROR_GRAPHICS_DEVICE_INVALID";
    case XR_ERROR_INSTANCE_LOST: return "XR_ERROR_INSTANCE_LOST";
    case XR_ERROR_SESSION_LOST: return "XR_ERROR_SESSION_LOST";
    case XR_ERROR_SWAPCHAIN_FORMAT_UNSUPPORTED: return "XR_ERROR_SWAPCHAIN_FORMAT_UNSUPPORTED";
    case XR_ERROR_PATH_UNSUPPORTED: return "XR_ERROR_PATH_UNSUPPORTED";
    default: break;
    }
    return "an OpenXR error";
}

std::string failed(const char* what, XrResult r) {
    std::ostringstream s;
    s << what << " failed: " << resultName(r) << " (" << static_cast<int>(r) << ")";
    return s.str();
}

std::vector<std::string> splitNames(const std::string& list) {
    std::vector<std::string> out;
    std::istringstream in(list);
    for (std::string name; in >> name;) out.push_back(name);
    return out;
}

bool isSrgb(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_A8B8G8R8_SRGB_PACK32: return true;
    default: return false;
    }
}

bool isBgr(VkFormat f) { return f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_B8G8R8A8_UNORM; }

xr::Pose toPose(const XrPosef& p) {
    xr::Pose out;
    out.position = glm::vec3(p.position.x, p.position.y, p.position.z);
    out.orientation = glm::quat(p.orientation.w, p.orientation.x, p.orientation.y, p.orientation.z);
    return out;
}

} // namespace

struct XrSession::Impl {
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system = XR_NULL_SYSTEM_ID;
    ::XrSession session = XR_NULL_HANDLE;
    XrSpace space = XR_NULL_HANDLE;
    std::string runtime, systemName;
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false;
    bool exitRequested = false;

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;

    struct EyeChain {
        XrSwapchain swapchain = XR_NULL_HANDLE;
        std::vector<XrSwapchainImageVulkanKHR> images;
        uint32_t acquired = 0;
        bool holding = false;
    };
    std::array<EyeChain, 2> chains;
    // The HUD panel (setPanel): a quad layer, its own swapchain.
    EyeChain panel;
    VkExtent2D panelExtent{};
    bool panelReadable = false;
    bool panelWanted = true;
    bool panelCopied = false;
    float panelDistance = 1.5f, panelWidth = 1.2f;
    xr::PanelFollow follow;
    uint32_t maxSwapchainWidth = 4096, maxSwapchainHeight = 4096;
    VkFormat eyeFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D eyeExtent{};
    bool eyesReadable = false;

    XrFrameState frame = made<XrFrameState>(XR_TYPE_FRAME_STATE);
    bool frameBegun = false;
    bool copied = false;
    std::array<XrView, 2> views{};
    std::array<Eye, 2> eyes{};
    uint64_t submitted = 0;

    // Controllers.
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction gripPose = XR_NULL_HANDLE, aimPose = XR_NULL_HANDLE, trigger = XR_NULL_HANDLE, squeeze = XR_NULL_HANDLE,
             stick = XR_NULL_HANDLE, primary = XR_NULL_HANDLE, menu = XR_NULL_HANDLE, haptic = XR_NULL_HANDLE;
    std::array<XrPath, 2> handPaths{};
    std::array<XrSpace, 2> gripSpaces{}, aimSpaces{};
    std::array<Hand, 2> hands{};

    // Bare hands (XR_EXT_hand_tracking).
    bool handExtension = false, handSupported = false;
    std::array<XrHandTrackerEXT, 2> handTrackers{};
    PFN_xrDestroyHandTrackerEXT destroyHandTracker = nullptr;
    PFN_xrLocateHandJointsEXT locateHandJoints = nullptr;
    std::array<xr::TrackedHand, 2> trackedHands{};

    // Passthrough: the see-through blend mode the runtime offers (or opaque).
    XrEnvironmentBlendMode seeThroughMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    bool passthroughOn = false;
    float eyeCoverage = 1.0f;
    void makeHandTrackers();
    void readTrackedHands();

    // Test readback.
    bool readbackWanted = false, readbackRecorded = false, readbackSubmitted = false;
    std::array<VkBuffer, 2> readBuffers{};
    std::array<VkDeviceMemory, 2> readMemory{};
    VkDeviceSize readSize = 0;
    bool panelReadWanted = false, panelReadRecorded = false, panelRead = false;
    VkBuffer panelBuffer = VK_NULL_HANDLE;
    VkDeviceMemory panelMemory = VK_NULL_HANDLE;
    VkDeviceSize panelReadSize = 0;
    glm::vec4 panelMean{0.0f};

    ~Impl() {
        for (int i = 0; i < 2; ++i) {
            if (readBuffers[static_cast<size_t>(i)]) vkDestroyBuffer(device, readBuffers[static_cast<size_t>(i)], nullptr);
            if (readMemory[static_cast<size_t>(i)]) vkFreeMemory(device, readMemory[static_cast<size_t>(i)], nullptr);
        }
        if (panelBuffer) vkDestroyBuffer(device, panelBuffer, nullptr);
        if (panelMemory) vkFreeMemory(device, panelMemory, nullptr);
        for (int i = 0; i < 2; ++i) {
            if (gripSpaces[static_cast<size_t>(i)]) xrDestroySpace(gripSpaces[static_cast<size_t>(i)]);
            if (aimSpaces[static_cast<size_t>(i)]) xrDestroySpace(aimSpaces[static_cast<size_t>(i)]);
        }
        for (XrHandTrackerEXT t : handTrackers)
            if (t && destroyHandTracker) destroyHandTracker(t);
        if (actionSet) xrDestroyActionSet(actionSet);
        for (EyeChain& c : chains)
            if (c.swapchain) xrDestroySwapchain(c.swapchain);
        if (panel.swapchain) xrDestroySwapchain(panel.swapchain);
        if (space) xrDestroySpace(space);
        if (session) {
            if (running) xrEndSession(session);
            xrDestroySession(session);
        }
        if (instance) xrDestroyInstance(instance);
    }

    template <typename Fn>
    bool proc(const char* name, Fn& fn) {
        return XR_SUCCEEDED(xrGetInstanceProcAddr(instance, name, reinterpret_cast<PFN_xrVoidFunction*>(&fn))) && fn;
    }

    XrPath path(const char* p) const {
        XrPath out = XR_NULL_PATH;
        xrStringToPath(instance, p, &out);
        return out;
    }

    bool makeActions(std::string* error);
    void suggest(const char* profile, const std::vector<std::pair<XrAction, std::string>>& bindings);
    void pollEvents();
    void readHands();
    bool makeReadback();
    bool hostBuffer(VkDeviceSize size, VkBuffer& buffer, VkDeviceMemory& memory);
    bool makeChain(EyeChain& c, VkExtent2D extent, bool& readable, std::string* error);
    // Copies `rect` of `src` (in TRANSFER_SRC) into `c`'s next image, all of
    // `extent`; with `readback`, also into that buffer. False when no image.
    bool blitInto(VkCommandBuffer cmd, VkImage src, const VkRect2D& rect, EyeChain& c, VkExtent2D extent, VkBuffer readback);
};

XrSession::XrSession() : m(std::make_unique<Impl>()) {}
XrSession::~XrSession() = default;

std::unique_ptr<XrSession> XrSession::start(const std::string& appName, std::string* error) {
    auto fail = [&](const std::string& why) -> std::unique_ptr<XrSession> {
        if (error) *error = why;
        return nullptr;
    };
    uint32_t extCount = 0;
    XrResult r = xrEnumerateInstanceExtensionProperties(nullptr, 0, &extCount, nullptr);
    if (XR_FAILED(r)) return fail(failed("finding an OpenXR runtime", r));
    std::vector<XrExtensionProperties> exts(extCount, made<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));
    xrEnumerateInstanceExtensionProperties(nullptr, extCount, &extCount, exts.data());
    const bool hasVulkan = std::any_of(exts.begin(), exts.end(), [](const XrExtensionProperties& e) {
        return std::strcmp(e.extensionName, XR_KHR_VULKAN_ENABLE_EXTENSION_NAME) == 0;
    });
    if (!hasVulkan) return fail("the OpenXR runtime has no " XR_KHR_VULKAN_ENABLE_EXTENSION_NAME);

    std::unique_ptr<XrSession> s(new XrSession());
    Impl& m = *s->m;
    auto offered = [&](const char* name) {
        return std::any_of(exts.begin(), exts.end(), [name](const XrExtensionProperties& e) { return std::strcmp(e.extensionName, name) == 0; });
    };
    std::vector<const char*> enabled = { XR_KHR_VULKAN_ENABLE_EXTENSION_NAME };
    m.handExtension = offered(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
    if (m.handExtension) enabled.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
    XrInstanceCreateInfo ci = made<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);
    std::strncpy(ci.applicationInfo.applicationName, appName.empty() ? "kke game" : appName.c_str(), XR_MAX_APPLICATION_NAME_SIZE - 1);
    std::strncpy(ci.applicationInfo.engineName, branding::kEngineName, XR_MAX_ENGINE_NAME_SIZE - 1);
    ci.applicationInfo.applicationVersion = 1;
    ci.applicationInfo.engineVersion = 1;
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0); // every 1.x runtime takes it; nothing here needs 1.1
    ci.enabledExtensionCount = static_cast<uint32_t>(enabled.size());
    ci.enabledExtensionNames = enabled.data();
    r = xrCreateInstance(&ci, &m.instance);
    if (XR_FAILED(r)) return fail(failed("xrCreateInstance", r));
    XrInstanceProperties ip = made<XrInstanceProperties>(XR_TYPE_INSTANCE_PROPERTIES);
    if (XR_SUCCEEDED(xrGetInstanceProperties(m.instance, &ip))) m.runtime = ip.runtimeName;

    XrSystemGetInfo gi = made<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);
    gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    r = xrGetSystem(m.instance, &gi, &m.system);
    if (XR_FAILED(r)) return fail(failed("xrGetSystem (a headset)", r));
    XrSystemProperties sp = made<XrSystemProperties>(XR_TYPE_SYSTEM_PROPERTIES);
    XrSystemHandTrackingPropertiesEXT handProps = made<XrSystemHandTrackingPropertiesEXT>(XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT);
    if (m.handExtension) sp.next = &handProps;
    if (XR_SUCCEEDED(xrGetSystemProperties(m.instance, m.system, &sp))) {
        m.handSupported = m.handExtension && handProps.supportsHandTracking == XR_TRUE;
        m.systemName = sp.systemName;
        if (sp.graphicsProperties.maxSwapchainImageWidth > 0) m.maxSwapchainWidth = sp.graphicsProperties.maxSwapchainImageWidth;
        if (sp.graphicsProperties.maxSwapchainImageHeight > 0) m.maxSwapchainHeight = sp.graphicsProperties.maxSwapchainImageHeight;
    }

    uint32_t viewCount = 0;
    r = xrEnumerateViewConfigurationViews(m.instance, m.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &viewCount, nullptr);
    if (XR_FAILED(r) || viewCount != 2) return fail("the headset has no stereo view (two eyes)");
    std::array<XrViewConfigurationView, 2> vv;
    vv.fill(made<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW));
    xrEnumerateViewConfigurationViews(m.instance, m.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &viewCount, vv.data());
    m.eyeExtent = { vv[0].recommendedImageRectWidth, vv[0].recommendedImageRectHeight };

    // What the runtime needs of the Vulkan device, before the device is made.
    PFN_xrGetVulkanInstanceExtensionsKHR instanceExts = nullptr;
    PFN_xrGetVulkanDeviceExtensionsKHR deviceExts = nullptr;
    if (!m.proc("xrGetVulkanInstanceExtensionsKHR", instanceExts) || !m.proc("xrGetVulkanDeviceExtensionsKHR", deviceExts))
        return fail("the OpenXR runtime's Vulkan functions are missing");
    auto names = [&](auto fn) {
        uint32_t n = 0;
        fn(m.instance, m.system, 0, &n, nullptr);
        std::string buf(n, '\0');
        if (n) fn(m.instance, m.system, n, &n, buf.data());
        return splitNames(buf.c_str());
    };
    VulkanDeviceNeeds needs;
    needs.instanceExtensions = names(instanceExts);
    needs.deviceExtensions = names(deviceExts);
    XrInstance inst = m.instance;
    XrSystemId sys = m.system;
    PFN_xrGetVulkanGraphicsDeviceKHR graphicsDevice = nullptr;
    if (m.proc("xrGetVulkanGraphicsDeviceKHR", graphicsDevice)) {
        needs.physicalDevice = [inst, sys, graphicsDevice](VkInstance vk) {
            VkPhysicalDevice pd = VK_NULL_HANDLE;
            if (XR_FAILED(graphicsDevice(inst, sys, vk, &pd))) return static_cast<VkPhysicalDevice>(VK_NULL_HANDLE);
            return pd;
        };
    }
    setVulkanDeviceNeeds(std::move(needs));
    log::get("XR")->info("OpenXR runtime {}, headset {}, {}x{} per eye", m.runtime, m.systemName, m.eyeExtent.width, m.eyeExtent.height);
    return s;
}

bool XrSession::bind(const GpuBinding& gpu, std::string* error) {
    const VkInstance instance = gpu.instance;
    const VkPhysicalDevice physicalDevice = gpu.physicalDevice;
    const VkDevice device = gpu.device;
    const uint32_t queueFamily = gpu.queueFamily, queueIndex = gpu.queueIndex;
    const VkFormat windowFormat = gpu.windowFormat;
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    m->physicalDevice = physicalDevice;
    m->device = device;
    vkGetDeviceQueue(device, queueFamily, queueIndex, &m->queue);

    // Required before xrCreateSession.
    PFN_xrGetVulkanGraphicsRequirementsKHR requirements = nullptr;
    if (!m->proc("xrGetVulkanGraphicsRequirementsKHR", requirements)) return fail("xrGetVulkanGraphicsRequirementsKHR is missing");
    XrGraphicsRequirementsVulkanKHR req = made<XrGraphicsRequirementsVulkanKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR);
    XrResult r = requirements(m->instance, m->system, &req);
    if (XR_FAILED(r)) return fail(failed("xrGetVulkanGraphicsRequirementsKHR", r));
    PFN_xrGetVulkanGraphicsDeviceKHR graphicsDevice = nullptr;
    if (m->proc("xrGetVulkanGraphicsDeviceKHR", graphicsDevice)) {
        VkPhysicalDevice wanted = VK_NULL_HANDLE;
        if (XR_SUCCEEDED(graphicsDevice(m->instance, m->system, instance, &wanted)) && wanted != physicalDevice)
            return fail("the window is on another GPU than the headset");
    }

    XrGraphicsBindingVulkanKHR binding = made<XrGraphicsBindingVulkanKHR>(XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR);
    binding.instance = instance;
    binding.physicalDevice = physicalDevice;
    binding.device = device;
    binding.queueFamilyIndex = queueFamily;
    binding.queueIndex = queueIndex;
    XrSessionCreateInfo sci = made<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);
    sci.next = &binding;
    sci.systemId = m->system;
    r = xrCreateSession(m->instance, &sci, &m->session);
    if (XR_FAILED(r)) return fail(failed("xrCreateSession", r));

    XrReferenceSpaceCreateInfo rs = made<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; // the head's starting point = the game's camera
    rs.poseInReferenceSpace.orientation.w = 1.0f;
    r = xrCreateReferenceSpace(m->session, &rs, &m->space);
    if (XR_FAILED(r)) return fail(failed("xrCreateReferenceSpace", r));

    // The eye format: the window's if the runtime has it, else one that
    // keeps its meaning (sRGB to sRGB, plain to plain) and can be blitted to.
    uint32_t nFormats = 0;
    xrEnumerateSwapchainFormats(m->session, 0, &nFormats, nullptr);
    std::vector<int64_t> formats(nFormats);
    xrEnumerateSwapchainFormats(m->session, nFormats, &nFormats, formats.data());
    auto blittable = [&](VkFormat f) {
        VkFormatProperties p{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice, f, &p);
        return (p.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) != 0;
    };
    const bool srgb = isSrgb(windowFormat);
    std::vector<VkFormat> order = { windowFormat };
    if (srgb) order.insert(order.end(), { VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB });
    else order.insert(order.end(), { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_A2B10G10R10_UNORM_PACK32 });
    for (VkFormat f : order) {
        if (std::find(formats.begin(), formats.end(), static_cast<int64_t>(f)) != formats.end() && blittable(f)) {
            m->eyeFormat = f;
            break;
        }
    }
    if (m->eyeFormat == VK_FORMAT_UNDEFINED)
        for (int64_t f : formats)
            if (isSrgb(static_cast<VkFormat>(f)) == srgb && blittable(static_cast<VkFormat>(f))) {
                m->eyeFormat = static_cast<VkFormat>(f);
                break;
            }
    if (m->eyeFormat == VK_FORMAT_UNDEFINED) return fail("the runtime offers no eye image format the window can be copied into");

    for (size_t eye = 0; eye < 2; ++eye) {
        bool readable = false;
        if (!m->makeChain(m->chains[eye], m->eyeExtent, readable, error)) return false;
        m->eyesReadable = readable && (eye == 0 || m->eyesReadable);
    }
    std::string actionError;
    if (!m->makeActions(&actionError)) log::get("XR")->warn("no controllers: {}", actionError);
    m->makeHandTrackers();

    uint32_t nModes = 0;
    xrEnumerateEnvironmentBlendModes(m->instance, m->system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &nModes, nullptr);
    std::vector<XrEnvironmentBlendMode> modes(nModes);
    xrEnumerateEnvironmentBlendModes(m->instance, m->system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, nModes, &nModes, modes.data());
    auto offers = [&](XrEnvironmentBlendMode mode) { return std::find(modes.begin(), modes.end(), mode) != modes.end(); };
    if (offers(XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND)) m->seeThroughMode = XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND;
    else if (offers(XR_ENVIRONMENT_BLEND_MODE_ADDITIVE)) m->seeThroughMode = XR_ENVIRONMENT_BLEND_MODE_ADDITIVE;
    log::get("XR")->info("passthrough: {}", m->seeThroughMode == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND ? "available (alpha blend)"
                                            : m->seeThroughMode == XR_ENVIRONMENT_BLEND_MODE_ADDITIVE  ? "available (additive)"
                                                                                                        : "this headset can't show the room");
    log::get("XR")->info("session made: eyes {}x{} in format {}", m->eyeExtent.width, m->eyeExtent.height, static_cast<int>(m->eyeFormat));
    return true;
}

bool XrSession::Impl::makeActions(std::string* error) {
    XrActionSetCreateInfo as = made<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);
    std::strcpy(as.actionSetName, "gameplay");
    std::strcpy(as.localizedActionSetName, "Gameplay");
    XrResult r = xrCreateActionSet(instance, &as, &actionSet);
    if (XR_FAILED(r)) {
        *error = failed("xrCreateActionSet", r);
        return false;
    }
    handPaths = { path("/user/hand/left"), path("/user/hand/right") };
    auto action = [&](XrAction& out, const char* name, const char* label, XrActionType type) {
        XrActionCreateInfo ai = made<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);
        std::strncpy(ai.actionName, name, XR_MAX_ACTION_NAME_SIZE - 1);
        std::strncpy(ai.localizedActionName, label, XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
        ai.actionType = type;
        ai.countSubactionPaths = 2;
        ai.subactionPaths = handPaths.data();
        return XR_SUCCEEDED(xrCreateAction(actionSet, &ai, &out));
    };
    if (!action(gripPose, "grip_pose", "Hand", XR_ACTION_TYPE_POSE_INPUT) || !action(aimPose, "aim_pose", "Pointer", XR_ACTION_TYPE_POSE_INPUT) ||
        !action(trigger, "trigger", "Trigger", XR_ACTION_TYPE_FLOAT_INPUT) || !action(squeeze, "squeeze", "Grip", XR_ACTION_TYPE_FLOAT_INPUT) ||
        !action(stick, "stick", "Stick", XR_ACTION_TYPE_VECTOR2F_INPUT) || !action(primary, "primary", "Primary button", XR_ACTION_TYPE_BOOLEAN_INPUT) ||
        !action(menu, "menu", "Menu", XR_ACTION_TYPE_BOOLEAN_INPUT) || !action(haptic, "haptic", "Rumble", XR_ACTION_TYPE_VIBRATION_OUTPUT)) {
        *error = "xrCreateAction failed";
        return false;
    }
    using B = std::vector<std::pair<XrAction, std::string>>;
    auto both = [&](B& b, XrAction a, const std::string& input) {
        b.emplace_back(a, "/user/hand/left/" + input);
        b.emplace_back(a, "/user/hand/right/" + input);
    };
    {
        B b;
        both(b, gripPose, "input/grip/pose");
        both(b, aimPose, "input/aim/pose");
        both(b, trigger, "input/select/click");
        both(b, menu, "input/menu/click");
        both(b, haptic, "output/haptic");
        suggest("/interaction_profiles/khr/simple_controller", b);
    }
    {
        B b;
        both(b, gripPose, "input/grip/pose");
        both(b, aimPose, "input/aim/pose");
        both(b, trigger, "input/trigger/value");
        both(b, squeeze, "input/squeeze/value");
        both(b, stick, "input/thumbstick");
        b.emplace_back(primary, "/user/hand/left/input/x/click");
        b.emplace_back(primary, "/user/hand/right/input/a/click");
        b.emplace_back(menu, "/user/hand/left/input/menu/click");
        both(b, haptic, "output/haptic");
        suggest("/interaction_profiles/oculus/touch_controller", b);
    }
    {
        B b;
        both(b, gripPose, "input/grip/pose");
        both(b, aimPose, "input/aim/pose");
        both(b, trigger, "input/trigger/value");
        both(b, squeeze, "input/squeeze/value");
        both(b, stick, "input/thumbstick");
        both(b, primary, "input/a/click");
        both(b, menu, "input/b/click");
        both(b, haptic, "output/haptic");
        suggest("/interaction_profiles/valve/index_controller", b);
    }
    {
        B b;
        both(b, gripPose, "input/grip/pose");
        both(b, aimPose, "input/aim/pose");
        both(b, trigger, "input/trigger/value");
        both(b, squeeze, "input/squeeze/click");
        both(b, stick, "input/trackpad");
        both(b, primary, "input/trackpad/click");
        both(b, menu, "input/menu/click");
        both(b, haptic, "output/haptic");
        suggest("/interaction_profiles/htc/vive_controller", b);
    }
    XrSessionActionSetsAttachInfo attach = made<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);
    attach.countActionSets = 1;
    attach.actionSets = &actionSet;
    r = xrAttachSessionActionSets(session, &attach);
    if (XR_FAILED(r)) {
        *error = failed("xrAttachSessionActionSets", r);
        return false;
    }
    for (size_t i = 0; i < 2; ++i) {
        XrActionSpaceCreateInfo si = made<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);
        si.subactionPath = handPaths[i];
        si.poseInActionSpace.orientation.w = 1.0f;
        si.action = gripPose;
        xrCreateActionSpace(session, &si, &gripSpaces[i]);
        si.action = aimPose;
        xrCreateActionSpace(session, &si, &aimSpaces[i]);
    }
    return true;
}

void XrSession::Impl::suggest(const char* profile, const std::vector<std::pair<XrAction, std::string>>& bindings) {
    std::vector<XrActionSuggestedBinding> b;
    b.reserve(bindings.size());
    for (const auto& [a, p] : bindings) b.push_back({ a, path(p.c_str()) });
    XrInteractionProfileSuggestedBinding s = made<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
    s.interactionProfile = path(profile);
    s.countSuggestedBindings = static_cast<uint32_t>(b.size());
    s.suggestedBindings = b.data();
    const XrResult r = xrSuggestInteractionProfileBindings(instance, &s);
    if (XR_FAILED(r)) log::get("XR")->warn("controller bindings for {}: {}", profile, failed("xrSuggestInteractionProfileBindings", r));
}

void XrSession::Impl::pollEvents() {
    XrEventDataBuffer ev = made<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
    while (xrPollEvent(instance, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            state = reinterpret_cast<const XrEventDataSessionStateChanged&>(ev).state;
            log::get("XR")->info("session state {}", static_cast<int>(state));
            if (state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo bi = made<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                const XrResult r = xrBeginSession(session, &bi);
                running = XR_SUCCEEDED(r);
                if (!running) log::get("XR")->error("{}", failed("xrBeginSession", r));
            } else if (state == XR_SESSION_STATE_STOPPING) {
                xrEndSession(session);
                running = false;
            } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                exitRequested = true;
                running = false;
            }
        } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            exitRequested = true;
            running = false;
        }
        ev = made<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
    }
}

void XrSession::Impl::readHands() {
    if (!actionSet) return;
    XrActiveActionSet active{ actionSet, XR_NULL_PATH };
    XrActionsSyncInfo sync = made<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    if (XR_FAILED(xrSyncActions(session, &sync))) return;
    for (size_t i = 0; i < 2; ++i) {
        Hand& h = hands[i];
        XrActionStateGetInfo gi = made<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
        gi.subactionPath = handPaths[i];
        XrActionStateFloat f = made<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
        gi.action = trigger;
        h.trigger = XR_SUCCEEDED(xrGetActionStateFloat(session, &gi, &f)) && f.isActive ? f.currentState : 0.0f;
        f = made<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
        gi.action = squeeze;
        h.squeeze = XR_SUCCEEDED(xrGetActionStateFloat(session, &gi, &f)) && f.isActive ? f.currentState : 0.0f;
        XrActionStateVector2f v = made<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);
        gi.action = stick;
        h.stick = XR_SUCCEEDED(xrGetActionStateVector2f(session, &gi, &v)) && v.isActive ? glm::vec2(v.currentState.x, v.currentState.y) : glm::vec2(0.0f);
        XrActionStateBoolean b = made<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);
        gi.action = primary;
        h.primary = XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &b)) && b.isActive && b.currentState;
        b = made<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);
        gi.action = menu;
        h.menu = XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &b)) && b.isActive && b.currentState;
        XrSpaceLocation loc = made<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
        const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        h.active = gripSpaces[i] && XR_SUCCEEDED(xrLocateSpace(gripSpaces[i], space, frame.predictedDisplayTime, &loc)) &&
                   (loc.locationFlags & valid) == valid;
        if (h.active) h.grip = toPose(loc.pose);
        loc = made<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
        if (aimSpaces[i] && XR_SUCCEEDED(xrLocateSpace(aimSpaces[i], space, frame.predictedDisplayTime, &loc)) && (loc.locationFlags & valid) == valid)
            h.aim = toPose(loc.pose);
    }
}

bool XrSession::beginFrame() {
    m->pollEvents();
    m->copied = false;
    if (!m->running || m->frameBegun) return false;
    m->frame = made<XrFrameState>(XR_TYPE_FRAME_STATE);
    XrResult r = xrWaitFrame(m->session, nullptr, &m->frame);
    if (XR_FAILED(r)) {
        log::get("XR")->error("{}", failed("xrWaitFrame", r));
        return false;
    }
    r = xrBeginFrame(m->session, nullptr);
    if (XR_FAILED(r)) {
        log::get("XR")->error("{}", failed("xrBeginFrame", r));
        return false;
    }
    m->frameBegun = true;
    if (!m->frame.shouldRender) return false;

    XrViewLocateInfo li = made<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = m->frame.predictedDisplayTime;
    li.space = m->space;
    XrViewState vs = made<XrViewState>(XR_TYPE_VIEW_STATE);
    uint32_t n = 0;
    m->views.fill(made<XrView>(XR_TYPE_VIEW));
    r = xrLocateViews(m->session, &li, &vs, 2, &n, m->views.data());
    const XrViewStateFlags valid = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    if (XR_FAILED(r) || n != 2 || (vs.viewStateFlags & valid) != valid) return false;
    for (size_t i = 0; i < 2; ++i) {
        m->eyes[i].pose = toPose(m->views[i].pose);
        const XrFovf& f = m->views[i].fov;
        m->eyes[i].fov = { f.angleLeft, f.angleRight, f.angleUp, f.angleDown };
    }
    xr::Pose head;
    head.position = (m->eyes[0].pose.position + m->eyes[1].pose.position) * 0.5f;
    head.orientation = m->eyes[0].pose.orientation;
    xr::followHead(m->follow, head);
    m->readHands();
    m->readTrackedHands();
    return true;
}

void XrSession::Impl::makeHandTrackers() {
    if (!handSupported) {
        log::get("XR")->info("hand tracking: {}", handExtension ? "this headset doesn't track bare hands" : "the runtime has none");
        return;
    }
    PFN_xrCreateHandTrackerEXT create = nullptr;
    if (!proc("xrCreateHandTrackerEXT", create) || !proc("xrDestroyHandTrackerEXT", destroyHandTracker) ||
        !proc("xrLocateHandJointsEXT", locateHandJoints)) {
        handSupported = false;
        return;
    }
    for (size_t i = 0; i < 2; ++i) {
        XrHandTrackerCreateInfoEXT ci = made<XrHandTrackerCreateInfoEXT>(XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT);
        ci.hand = i == 0 ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT;
        ci.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
        const XrResult r = create(session, &ci, &handTrackers[i]);
        if (XR_FAILED(r)) {
            log::get("XR")->warn("hand tracking: {}", failed("xrCreateHandTrackerEXT", r));
            handSupported = false;
            return;
        }
    }
    log::get("XR")->info("hand tracking: on");
}

void XrSession::Impl::readTrackedHands() {
    static_assert(xr::kHandJoints == XR_HAND_JOINT_COUNT_EXT, "xr::HandJoint follows OpenXR's joint order");
    for (size_t i = 0; i < 2; ++i) {
        xr::TrackedHand& out = trackedHands[i];
        out.tracked = false;
        out.pinch = 0.0f;
        if (!handSupported || !handTrackers[i]) continue;
        std::array<XrHandJointLocationEXT, XR_HAND_JOINT_COUNT_EXT> joints{};
        XrHandJointLocationsEXT locations = made<XrHandJointLocationsEXT>(XR_TYPE_HAND_JOINT_LOCATIONS_EXT);
        locations.jointCount = XR_HAND_JOINT_COUNT_EXT;
        locations.jointLocations = joints.data();
        XrHandJointsLocateInfoEXT li = made<XrHandJointsLocateInfoEXT>(XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT);
        li.baseSpace = space;
        li.time = frame.predictedDisplayTime;
        if (XR_FAILED(locateHandJoints(handTrackers[i], &li, &locations)) || !locations.isActive) continue;
        const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((joints[XR_HAND_JOINT_PALM_EXT].locationFlags & valid) != valid) continue;
        for (size_t j = 0; j < joints.size(); ++j) {
            out.joints[j] = toPose(joints[j].pose);
            out.radius[j] = joints[j].radius;
        }
        out.tracked = true;
        out.pinch = xr::pinchStrength(out);
    }
}

bool XrSession::handTrackingAvailable() const { return m->handSupported; }

bool XrSession::setPassthrough(bool on) {
    m->passthroughOn = on && m->seeThroughMode != XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    return m->passthroughOn == on;
}
bool XrSession::passthroughAvailable() const { return m->seeThroughMode != XR_ENVIRONMENT_BLEND_MODE_OPAQUE; }
bool XrSession::passthrough() const { return m->passthroughOn; }
float XrSession::eyeCoverage() const { return m->eyeCoverage; }
const xr::TrackedHand& XrSession::trackedHand(int i) const { return m->trackedHands[static_cast<size_t>(std::clamp(i, 0, 1))]; }

bool XrSession::frameBegun() const { return m->frameBegun; }
bool XrSession::shouldRender() const { return m->frameBegun && m->frame.shouldRender; }

bool XrSession::Impl::makeChain(EyeChain& c, VkExtent2D extent, bool& readable, std::string* error) {
    XrSwapchainCreateInfo sc = made<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);
    sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT;
    sc.format = eyeFormat;
    sc.sampleCount = 1;
    sc.width = extent.width;
    sc.height = extent.height;
    sc.faceCount = 1;
    sc.arraySize = 1;
    sc.mipCount = 1;
    XrResult r = xrCreateSwapchain(session, &sc, &c.swapchain);
    readable = XR_SUCCEEDED(r);
    if (XR_FAILED(r)) { // no reading back (tests only): copy in, no more
        sc.usageFlags &= ~static_cast<XrSwapchainUsageFlags>(XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT);
        r = xrCreateSwapchain(session, &sc, &c.swapchain);
    }
    if (XR_FAILED(r)) {
        if (error) *error = failed("xrCreateSwapchain", r);
        c.swapchain = XR_NULL_HANDLE;
        return false;
    }
    uint32_t n = 0;
    xrEnumerateSwapchainImages(c.swapchain, 0, &n, nullptr);
    c.images.assign(n, made<XrSwapchainImageVulkanKHR>(XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR));
    xrEnumerateSwapchainImages(c.swapchain, n, &n, reinterpret_cast<XrSwapchainImageBaseHeader*>(c.images.data()));
    return true;
}

bool XrSession::Impl::hostBuffer(VkDeviceSize size, VkBuffer& buffer, VkDeviceMemory& memory) {
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &mp);
    VkBufferCreateInfo bi = vkMade<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
    bi.size = size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(device, &bi, nullptr, &buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device, buffer, &req);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = UINT32_MAX;
    for (uint32_t t = 0; t < mp.memoryTypeCount; ++t)
        if ((req.memoryTypeBits & (1u << t)) && (mp.memoryTypes[t].propertyFlags & want) == want) {
            type = t;
            break;
        }
    if (type == UINT32_MAX) return false;
    VkMemoryAllocateInfo ai = vkMade<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = type;
    if (vkAllocateMemory(device, &ai, nullptr, &memory) != VK_SUCCESS) return false;
    vkBindBufferMemory(device, buffer, memory, 0);
    return true;
}

bool XrSession::Impl::makeReadback() {
    readSize = VkDeviceSize(eyeExtent.width) * eyeExtent.height * 4;
    for (size_t i = 0; i < 2; ++i)
        if (!hostBuffer(readSize, readBuffers[i], readMemory[i])) return false;
    return true;
}

bool XrSession::Impl::blitInto(VkCommandBuffer cmd, VkImage src, const VkRect2D& r, EyeChain& c, VkExtent2D extent, VkBuffer readback) {
    XrSwapchainImageAcquireInfo acq = made<XrSwapchainImageAcquireInfo>(XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO);
    if (XR_FAILED(xrAcquireSwapchainImage(c.swapchain, &acq, &c.acquired))) return false;
    c.holding = true;
    XrSwapchainImageWaitInfo wait = made<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
    wait.timeout = 1000000000; // 1 s in nanoseconds
    if (XR_FAILED(xrWaitSwapchainImage(c.swapchain, &wait))) return false;
    const auto dst = c.images[c.acquired].image;

    VkImageMemoryBarrier b = vkMade<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = dst;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; // all of it is overwritten
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);

    VkImageBlit blit{};
    blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    blit.srcOffsets[0] = { r.offset.x, r.offset.y, 0 };
    blit.srcOffsets[1] = { r.offset.x + static_cast<int32_t>(r.extent.width), r.offset.y + static_cast<int32_t>(r.extent.height), 1 };
    blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    blit.dstOffsets[1] = { static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1 };
    vkCmdBlitImage(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

    VkImageLayout last = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkAccessFlags lastAccess = VK_ACCESS_TRANSFER_WRITE_BIT;
    if (readback) {
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy copy{};
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copy.imageExtent = { extent.width, extent.height, 1 };
        vkCmdCopyImageToBuffer(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &copy);
        last = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        lastAccess = VK_ACCESS_TRANSFER_READ_BIT;
        VkMemoryBarrier hb = vkMade<VkMemoryBarrier>(VK_STRUCTURE_TYPE_MEMORY_BARRIER);
        hb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, nullptr, 0, nullptr);
    }
    // The runtime takes the image back as a colour attachment (the OpenXR Vulkan rule).
    b.oldLayout = last;
    b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.srcAccessMask = lastAccess;
    b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    return true;
}

namespace {
// `image` from PRESENT_SRC to TRANSFER_SRC (or back).
void transferSource(VkCommandBuffer cmd, VkImage image, bool back) {
    VkImageMemoryBarrier src = vkMade<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
    src.srcQueueFamilyIndex = src.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    src.image = image;
    src.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    src.oldLayout = back ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    src.newLayout = back ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    src.srcAccessMask = back ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    src.dstAccessMask = back ? 0 : VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd, back ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         back ? VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &src);
}
} // namespace

void XrSession::copyEyes(const ImageCopy& from) {
    const VkCommandBuffer cmd = from.cmd;
    const VkImage image = from.image;
    const VkRect2D* rects = from.rects;
    if (!shouldRender() || m->copied) return;
    const bool readback = m->readbackWanted && m->eyesReadable && (m->readBuffers[0] || m->makeReadback());
    transferSource(cmd, image, false);
    bool both = true;
    for (size_t eye = 0; eye < 2; ++eye)
        both = m->blitInto(cmd, image, rects[eye], m->chains[eye], m->eyeExtent, readback ? m->readBuffers[eye] : VK_NULL_HANDLE) && both;
    if (readback) {
        m->readbackWanted = false;
        m->readbackRecorded = true;
    }
    transferSource(cmd, image, true);
    m->copied = both;
}

void XrSession::setPanel(bool on, float distanceMetres, float widthMetres) {
    m->panelWanted = on;
    m->panelDistance = std::max(0.1f, distanceMetres);
    m->panelWidth = std::max(0.01f, widthMetres);
}

bool XrSession::panelOn() const { return m->panelWanted; }

xr::Pose XrSession::panelPose() const { return xr::panelPose(m->follow, m->panelDistance); }

void XrSession::copyPanel(const ImageCopy& from) {
    const VkCommandBuffer cmd = from.cmd;
    const VkImage image = from.image;
    const VkExtent2D extent = from.extent;
    if (!m->panelWanted || !shouldRender() || m->panelCopied || !image || extent.width == 0 || extent.height == 0) return;
    // The panel keeps the window's shape, as large as the runtime allows.
    const float fit = std::min({ 1.0f, static_cast<float>(m->maxSwapchainWidth) / static_cast<float>(extent.width),
                                 static_cast<float>(m->maxSwapchainHeight) / static_cast<float>(extent.height) });
    const VkExtent2D size{ std::max(1u, static_cast<uint32_t>(static_cast<float>(extent.width) * fit)),
                           std::max(1u, static_cast<uint32_t>(static_cast<float>(extent.height) * fit)) };
    if (!m->panel.swapchain || m->panelExtent.width != size.width || m->panelExtent.height != size.height) {
        if (m->panel.holding) return;
        if (m->panel.swapchain) xrDestroySwapchain(m->panel.swapchain); // the window was resized
        m->panel = Impl::EyeChain{};
        if (m->panelBuffer) vkDestroyBuffer(m->device, m->panelBuffer, nullptr);
        if (m->panelMemory) vkFreeMemory(m->device, m->panelMemory, nullptr);
        m->panelBuffer = VK_NULL_HANDLE;
        m->panelMemory = VK_NULL_HANDLE;
        std::string error;
        if (!m->makeChain(m->panel, size, m->panelReadable, &error)) {
            log::get("XR")->warn("no HUD panel in the headset: {}", error);
            m->panelWanted = false;
            return;
        }
        m->panelExtent = size;
    }
    const bool readback = m->panelReadWanted && m->panelReadable &&
                          (m->panelBuffer || m->hostBuffer(VkDeviceSize(size.width) * size.height * 4, m->panelBuffer, m->panelMemory));
    transferSource(cmd, image, false);
    m->panelCopied = m->blitInto(cmd, image, VkRect2D{ { 0, 0 }, extent }, m->panel, size, readback ? m->panelBuffer : VK_NULL_HANDLE);
    if (readback) {
        m->panelReadWanted = false;
        m->panelReadRecorded = true;
        m->panelReadSize = VkDeviceSize(size.width) * size.height * 4;
    }
    transferSource(cmd, image, true);
}

void XrSession::endFrame() {
    if (!m->frameBegun) return;
    bool held = false;
    for (Impl::EyeChain& c : m->chains) {
        if (!c.holding) continue;
        XrSwapchainImageReleaseInfo rel = made<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
        xrReleaseSwapchainImage(c.swapchain, &rel);
        c.holding = false;
        held = true;
    }
    const bool panelHeld = m->panel.holding;
    if (m->panel.holding) {
        XrSwapchainImageReleaseInfo rel = made<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
        xrReleaseSwapchainImage(m->panel.swapchain, &rel);
        m->panel.holding = false;
    }
    if (m->readbackRecorded) m->readbackSubmitted = true;

    std::array<XrCompositionLayerProjectionView, 2> pv{};
    XrCompositionLayerProjection layer = made<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);
    XrCompositionLayerQuad quad = made<XrCompositionLayerQuad>(XR_TYPE_COMPOSITION_LAYER_QUAD);
    const XrCompositionLayerBaseHeader* layers[] = { reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer),
                                                     reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad) };
    const bool show = held && m->copied && m->frame.shouldRender;
    const bool showPanel = show && panelHeld && m->panelCopied;
    if (showPanel) {
        // Over the eyes, with the overlay's own (premultiplied) alpha.
        const xr::Pose p = xr::panelPose(m->follow, m->panelDistance);
        quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        quad.space = m->space;
        quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        quad.subImage.swapchain = m->panel.swapchain;
        quad.subImage.imageRect.extent = { static_cast<int32_t>(m->panelExtent.width), static_cast<int32_t>(m->panelExtent.height) };
        quad.pose.orientation = { p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w };
        quad.pose.position = { p.position.x, p.position.y, p.position.z };
        quad.size = { m->panelWidth, m->panelWidth * static_cast<float>(m->panelExtent.height) / static_cast<float>(m->panelExtent.width) };
        if (m->panelReadRecorded) m->panelRead = true;
    }
    if (show) {
        for (size_t i = 0; i < 2; ++i) {
            pv[i] = made<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW);
            pv[i].pose = m->views[i].pose;
            pv[i].fov = m->views[i].fov;
            pv[i].subImage.swapchain = m->chains[i].swapchain;
            pv[i].subImage.imageRect.extent = { static_cast<int32_t>(m->eyeExtent.width), static_cast<int32_t>(m->eyeExtent.height) };
        }
        layer.space = m->space;
        // Passthrough with alpha: the eyes' alpha (premultiplied) says where the room shows.
        if (m->passthroughOn && m->seeThroughMode == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND)
            layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        layer.viewCount = 2;
        layer.views = pv.data();
    }
    XrFrameEndInfo fe = made<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
    fe.displayTime = m->frame.predictedDisplayTime;
    fe.environmentBlendMode = m->passthroughOn ? m->seeThroughMode : XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    fe.layerCount = show ? (showPanel ? 2 : 1) : 0;
    fe.layers = show ? layers : nullptr;
    const XrResult r = xrEndFrame(m->session, &fe);
    m->frameBegun = false;
    m->copied = false;
    m->panelCopied = false;
    if (XR_FAILED(r)) log::get("XR")->error("{}", failed("xrEndFrame", r));
    else if (show) ++m->submitted;
}

const std::array<XrSession::Eye, 2>& XrSession::eyes() const { return m->eyes; }
const XrSession::Hand& XrSession::hand(int i) const { return m->hands[static_cast<size_t>(std::clamp(i, 0, 1))]; }

void XrSession::vibrate(int hand, float amplitude, float seconds) {
    if (!m->haptic || !m->running) return;
    XrHapticVibration v = made<XrHapticVibration>(XR_TYPE_HAPTIC_VIBRATION);
    v.amplitude = std::clamp(amplitude, 0.0f, 1.0f);
    v.duration = static_cast<XrDuration>(std::max(0.0f, seconds) * 1e9f);
    v.frequency = XR_FREQUENCY_UNSPECIFIED;
    XrHapticActionInfo hi = made<XrHapticActionInfo>(XR_TYPE_HAPTIC_ACTION_INFO);
    hi.action = m->haptic;
    hi.subactionPath = m->handPaths[static_cast<size_t>(std::clamp(hand, 0, 1))];
    xrApplyHapticFeedback(m->session, &hi, reinterpret_cast<const XrHapticBaseHeader*>(&v));
}

std::string XrSession::runtimeName() const { return m->runtime; }
std::string XrSession::systemName() const { return m->systemName; }
xr::Size XrSession::eyeExtent() const { return { m->eyeExtent.width, m->eyeExtent.height }; }
int XrSession::state() const { return static_cast<int>(m->state); }
bool XrSession::running() const { return m->running; }
bool XrSession::exitRequested() const { return m->exitRequested; }
uint64_t XrSession::framesSubmitted() const { return m->submitted; }

void XrSession::requestEyeReadback() {
    m->readbackWanted = true;
    m->readbackRecorded = m->readbackSubmitted = false;
    m->panelReadWanted = true;
    m->panelReadRecorded = m->panelRead = false;
}

bool XrSession::panelMean(glm::vec4& mean) const {
    if (!m->panelRead) return false;
    mean = m->panelMean;
    return true;
}

bool XrSession::takeEyeMeans(std::array<glm::vec3, 2>& means) {
    if (!m->readbackSubmitted) return false;
    vkQueueWaitIdle(m->queue); // tests only: the copy is done
    const size_t pixels = size_t(m->eyeExtent.width) * m->eyeExtent.height;
    for (size_t eye = 0; eye < 2; ++eye) {
        void* data = nullptr;
        if (vkMapMemory(m->device, m->readMemory[eye], 0, m->readSize, 0, &data) != VK_SUCCESS) return false;
        const uint8_t* p = static_cast<const uint8_t*>(data);
        glm::dvec3 sum(0.0);
        double alpha = 0.0;
        for (size_t i = 0; i < pixels; ++i) {
            sum += glm::dvec3(p[i * 4], p[i * 4 + 1], p[i * 4 + 2]);
            alpha += p[i * 4 + 3];
        }
        vkUnmapMemory(m->device, m->readMemory[eye]);
        if (eye == 0) m->eyeCoverage = 0.0f;
        m->eyeCoverage += static_cast<float>(alpha / (2.0 * 255.0 * static_cast<double>(std::max<size_t>(pixels, 1))));
        glm::vec3 mean = glm::vec3(sum / (255.0 * static_cast<double>(std::max<size_t>(pixels, 1))));
        if (isBgr(m->eyeFormat)) std::swap(mean.r, mean.b);
        means[eye] = mean;
    }
    if (m->panelRead) {
        void* data = nullptr;
        if (vkMapMemory(m->device, m->panelMemory, 0, m->panelReadSize, 0, &data) == VK_SUCCESS) {
            const uint8_t* p = static_cast<const uint8_t*>(data);
            const size_t n = static_cast<size_t>(m->panelReadSize / 4);
            glm::dvec4 sum(0.0);
            for (size_t i = 0; i < n; ++i) sum += glm::dvec4(p[i * 4], p[i * 4 + 1], p[i * 4 + 2], p[i * 4 + 3]);
            vkUnmapMemory(m->device, m->panelMemory);
            m->panelMean = glm::vec4(sum / (255.0 * static_cast<double>(std::max<size_t>(n, 1))));
            if (isBgr(m->eyeFormat)) std::swap(m->panelMean.r, m->panelMean.b);
        } else {
            m->panelRead = false;
        }
    }
    m->readbackSubmitted = m->readbackRecorded = false;
    return true;
}

#else // !KKE_ENABLE_XR: the engine was built without OpenXR

struct XrSession::Impl {};
XrSession::XrSession() : m(std::make_unique<Impl>()) {}
XrSession::~XrSession() = default;
std::unique_ptr<XrSession> XrSession::start(const std::string&, std::string* error) {
    if (error) *error = "this build has no OpenXR (KKE_ENABLE_XR=OFF)";
    return nullptr;
}
bool XrSession::bind(const GpuBinding&, std::string*) { return false; }
bool XrSession::beginFrame() { return false; }
bool XrSession::frameBegun() const { return false; }
bool XrSession::shouldRender() const { return false; }
void XrSession::copyEyes(const ImageCopy&) {}
void XrSession::setPanel(bool, float, float) {}
bool XrSession::panelOn() const { return false; }
void XrSession::copyPanel(const ImageCopy&) {}
xr::Pose XrSession::panelPose() const { return {}; }
void XrSession::endFrame() {}
const std::array<XrSession::Eye, 2>& XrSession::eyes() const {
    static const std::array<Eye, 2> none{};
    return none;
}
const XrSession::Hand& XrSession::hand(int) const {
    static const Hand none{};
    return none;
}
void XrSession::vibrate(int, float, float) {}
std::string XrSession::runtimeName() const { return {}; }
std::string XrSession::systemName() const { return {}; }
xr::Size XrSession::eyeExtent() const { return {}; }
int XrSession::state() const { return 0; }
bool XrSession::running() const { return false; }
bool XrSession::exitRequested() const { return false; }
uint64_t XrSession::framesSubmitted() const { return 0; }
void XrSession::requestEyeReadback() {}
bool XrSession::takeEyeMeans(std::array<glm::vec3, 2>&) { return false; }
bool XrSession::panelMean(glm::vec4&) const { return false; }
bool XrSession::handTrackingAvailable() const { return false; }
bool XrSession::setPassthrough(bool on) { return !on; }
bool XrSession::passthroughAvailable() const { return false; }
bool XrSession::passthrough() const { return false; }
float XrSession::eyeCoverage() const { return 1.0f; }
const xr::TrackedHand& XrSession::trackedHand(int) const {
    static const xr::TrackedHand none{};
    return none;
}

#endif

} // namespace kke
