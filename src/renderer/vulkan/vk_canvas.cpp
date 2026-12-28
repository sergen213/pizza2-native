#include "renderer/vulkan/vma.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <dlfcn.h>
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include "core/log.h"
#include "renderer/canvas_core.h"

namespace pc2::render {
namespace {
using log::Cat;

constexpr uint32_t kVertexSpirv[] = {
#include "sprite.vert.spv.inc"
};
constexpr uint32_t kFragmentSpirv[] = {
#include "sprite.frag.spv.inc"
};

constexpr VkFormat kImageFormat = VK_FORMAT_R8G8B8A8_UNORM, kBlockFormats[] = {VK_FORMAT_BC7_UNORM_BLOCK, VK_FORMAT_BC1_RGB_UNORM_BLOCK}; // by BlockFormat
constexpr VkDeviceSize kStreamOnCard = 24u << 20;      // enough for the frames in flight, but not for large pictures
constexpr VkDeviceSize kMemoryBlock = 32u << 20;        // the allocator's own 256 MiB leave a lot unused; images above half of it get memory of their own
constexpr size_t kOwnMemory = 768u << 10;             // so does an image whose first level is this large: small ones would settle in the hole it leaves, and keep the block
constexpr uint32_t kSlots = 2;                         // frames the CPU may be ahead
constexpr uint64_t kAcquireTimeout = 100'000'000;      // ns; an occluded FIFO window may never get an image back
constexpr VkAccessFlags kWrites = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
constexpr VkBufferUsageFlags kChunkUsage =
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

#define INSTANCE_FUNCTIONS(X) \
    X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties) X(GetPhysicalDeviceProperties2) \
    X(GetPhysicalDeviceFeatures2) X(GetPhysicalDeviceQueueFamilyProperties) X(EnumerateDeviceExtensionProperties) \
    X(CreateDevice) X(GetDeviceProcAddr) X(GetPhysicalDeviceSurfaceSupportKHR) X(GetPhysicalDeviceSurfaceFormatsKHR) \
    X(GetPhysicalDeviceSurfacePresentModesKHR) X(GetPhysicalDeviceSurfaceCapabilitiesKHR)
#define DEVICE_FUNCTIONS(X) \
    X(DestroyDevice) X(DeviceWaitIdle) X(GetDeviceQueue) X(QueueSubmit) X(QueuePresentKHR) \
    X(CreateSwapchainKHR) X(DestroySwapchainKHR) X(GetSwapchainImagesKHR) X(AcquireNextImageKHR) \
    X(CreateCommandPool) X(DestroyCommandPool) X(ResetCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) \
    X(EndCommandBuffer) X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(CreateSemaphore) X(DestroySemaphore) \
    X(CreateQueryPool) X(DestroyQueryPool) X(CmdResetQueryPool) X(CmdWriteTimestamp) X(GetQueryPoolResults) \
    X(CreateImageView) X(DestroyImageView) X(CreateSampler) X(DestroySampler) X(CreateShaderModule) X(DestroyShaderModule) \
    X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) X(CreateDescriptorPool) X(DestroyDescriptorPool) \
    X(ResetDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CreatePipelineLayout) X(DestroyPipelineLayout) \
    X(CreateGraphicsPipelines) X(DestroyPipeline) X(CreateRenderPass) X(DestroyRenderPass) X(CreateFramebuffer) \
    X(DestroyFramebuffer) X(CmdBeginRenderPass) X(CmdEndRenderPass) X(CmdPipelineBarrier) X(CmdClearColorImage) \
    X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) X(CmdBlitImage) X(CmdBindPipeline) X(CmdBindDescriptorSets) \
    X(CmdBindVertexBuffers) X(CmdPushConstants) X(CmdSetViewport) X(CmdSetScissor) X(CmdDraw)

struct Api {
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr = nullptr;
#define X(n) PFN_vk##n n = nullptr;
    INSTANCE_FUNCTIONS(X) DEVICE_FUNCTIONS(X)
#undef X
    PFN_vkCmdBeginRenderingKHR CmdBeginRendering = nullptr;
    PFN_vkCmdEndRenderingKHR CmdEndRendering = nullptr;

    bool load_instance(VkInstance instance) {
        bool ok = true;
#define X(n) ok = (n = reinterpret_cast<PFN_vk##n>(GetInstanceProcAddr(instance, "vk" #n))) && ok;
        INSTANCE_FUNCTIONS(X)
#undef X
        return ok;
    }
    bool load_device(VkDevice device) {
        bool ok = true;
#define X(n) ok = (n = reinterpret_cast<PFN_vk##n>(GetDeviceProcAddr(device, "vk" #n))) && ok;
        DEVICE_FUNCTIONS(X)
#undef X
        return ok;
    }
};

bool env_set(const char* name) { const char* v = std::getenv(name); return v && *v && *v != '0'; }

struct VulkanImage final : Image {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation memory = nullptr; // null for swapchain images
    VkImageView view = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE; // only without dynamic rendering
    VkDeviceSize bytes = 0;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; // everything since the last barrier
    VkAccessFlags access = 0;
    uint64_t frame = 0; // last frame whose main command buffer uses it
};

struct Chunk {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation memory = nullptr;
    std::byte* data = nullptr;
    VkDeviceSize size = 0, used = 0; // size 0: given back, the entry is free
    uint64_t frame = 0;              // the last one that needed it
    bool on_card = false;            // or in the computer's memory
};

class VulkanCanvas final : public CanvasCore {
public:
    VulkanCanvas(SDL_Window* window, bool vsync) : window_(window), vsync_(vsync) {}
    ~VulkanCanvas() override;
    bool init(bool allow_software, std::string& error);
    void resize() override { swapchain_stale_ = true; suboptimal_seen_ = false; }
    void set_vsync(bool on) override { swapchain_stale_ |= on != vsync_; vsync_ = on; }

protected:
    std::unique_ptr<Image> make_image(int w, int h, int levels, Use) override;
    void release_image(std::unique_ptr<Image>) override;
    Stream stream(size_t bytes) override;
    void copy_to_image(Image&, int level, Rect, const Stream&) override;
    void clear_image(Image&) override;
    void build_mips(Image&) override;
    void render(const Pass&) override;
    void submit() override { if (start()) finish_frame(false); }
    bool begin_present(int& w, int& h) override;
    void end_present(const Pass&) override;
    bool read_image(Image&, uint32_t* rgba) override;
    void window_size(int& w, int& h) const override { SDL_GetWindowSizeInPixels(window_, &w, &h); }

private:
    struct Slot {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer early = nullptr, main = nullptr, window = nullptr; // executed in this order
        VkFence done = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
        VkQueryPool queries = VK_NULL_HANDLE; // begin/end of early+main, begin/end of window
        bool submitted = false, presented = false;
        std::vector<uint32_t> chunks;         // the last one is being filled
        std::vector<VkDescriptorPool> descriptor_pools;
        size_t pools_used = 0;
        uint32_t sets_left = 0;
        std::vector<std::unique_ptr<VulkanImage>> garbage;
    };
    struct Target { VkFormat format = VK_FORMAT_UNDEFINED; VkPipeline pipeline = VK_NULL_HANDLE; VkRenderPass passes[2] = {}; }; // [clear]

    bool check(VkResult, const char* what);
    std::string_view failing_;
    uint64_t failures_ = 0;
    bool create_surface(std::string& error);
    bool pick_device(bool allow_software, std::string& error);
    bool create_device(std::string& error);
    bool create_objects(std::string& error);
    Target* target_for(VkFormat);
    bool create_target_view(VulkanImage&, VkFormat, bool grey = false);
    bool create_swapchain(int w, int h);
    void destroy_swapchain();
    bool start();
    void recycle(Slot&);
    void finish_frame(bool present);
    bool wait(VkFence);
    void transition(VkCommandBuffer, VulkanImage&, VkImageLayout, VkPipelineStageFlags, VkAccessFlags, bool discard = false);
    VkCommandBuffer transfer_commands(const VulkanImage& i) { return i.frame == frame_ ? slot().main : slot().early; }
    VkDescriptorSet allocate_set();
    void record(VkCommandBuffer, const Pass&, VulkanImage& target, VkFormat);
    void destroy_now(VulkanImage&);
    Slot& slot() { return slots_[slot_index_]; }
    static VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
                                                     const VkDebugUtilsMessengerCallbackDataEXT*, void*);

    SDL_Window* window_;
    bool vsync_;
    Api vk_;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice gpu_ = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties_{};
    uint32_t family_ = 0, timestamp_bits_ = 0;
    bool dynamic_rendering_ = false;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = nullptr;

    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
    VkShaderModule vertex_ = VK_NULL_HANDLE, fragment_ = VK_NULL_HANDLE;
    std::vector<Target> targets_;
    std::unique_ptr<VulkanImage> blank_; // fills unused descriptors

    Slot slots_[kSlots];
    uint32_t slot_index_ = 0;
    uint64_t frame_ = 1;
    bool recording_ = false;
    std::vector<Chunk> chunks_;
    std::vector<uint32_t> free_chunks_;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchain_format_ = VK_FORMAT_UNDEFINED;
    std::vector<std::unique_ptr<VulkanImage>> swapchain_images_;
    std::vector<VkSemaphore> rendered_; // one per swapchain image: free again when that image is acquired again
    uint32_t image_index_ = 0;
    int asked_w_ = 0, asked_h_ = 0;
    bool swapchain_stale_ = true, suboptimal_seen_ = false;
};

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanCanvas::on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                                        const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ++static_cast<VulkanCanvas*>(user)->stats_.api_errors;
    log::write(severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? log::Level::Error : log::Level::Warn, Cat::Renderer, data->pMessage);
    return VK_FALSE;
}

bool VulkanCanvas::check(VkResult r, const char* what) {
    if (r >= 0) return true;
    failures_ = what == failing_ ? failures_ + 1 : 1;
    failing_ = what;
    if (std::has_single_bit(failures_)) log::error(Cat::Renderer, "{} failed: VkResult {}, {} times in a row", what, int(r), failures_); // not for every picture of every frame
    if (r == VK_ERROR_DEVICE_LOST) lost_ = true;
    return false;
}

// ---------------------------------------------------------------------------------------------------- setup

// One instance serves the whole process and is never destroyed: after vkDestroyInstance, the NVIDIA Wayland driver
// (580.196.11) jumps to a null pointer when a swapchain made through any other instance is destroyed.
VkInstance shared_instance(PFN_vkGetInstanceProcAddr get, std::string& error) {
    static VkInstance instance = VK_NULL_HANDLE;
    if (instance) return instance;
    const auto create = reinterpret_cast<PFN_vkCreateInstance>(get(VK_NULL_HANDLE, "vkCreateInstance"));
    const auto version_of = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(get(VK_NULL_HANDLE, "vkEnumerateInstanceVersion"));
    const auto list_layers = reinterpret_cast<PFN_vkEnumerateInstanceLayerProperties>(get(VK_NULL_HANDLE, "vkEnumerateInstanceLayerProperties"));
    uint32_t version = VK_API_VERSION_1_0;
    if (version_of) version_of(&version);
    if (!create || !list_layers || version < VK_API_VERSION_1_2) { error = "the Vulkan loader is older than 1.2"; return VK_NULL_HANDLE; }

    uint32_t count = 0;
    const char* const* wanted = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!wanted) { error = SDL_GetError(); return VK_NULL_HANDLE; }
    std::vector<const char*> extensions(wanted, wanted + count);

    constexpr const char* kValidation = "VK_LAYER_KHRONOS_validation";
    bool validate = env_set("PC2_VK_VALIDATION");
    if (validate) {
        uint32_t n = 0;
        list_layers(&n, nullptr);
        std::vector<VkLayerProperties> layers(n);
        list_layers(&n, layers.data());
        validate = std::ranges::any_of(layers, [](const auto& l) { return !std::strcmp(l.layerName, kValidation); });
        if (!validate) log::warn(Cat::Renderer, "PC2_VK_VALIDATION is set but {} is not installed", kValidation);
    }
    const VkBool32 on = VK_TRUE;
    const VkLayerSettingEXT setting{kValidation, "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &on};
    VkLayerSettingsCreateInfoEXT settings{.sType = VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT};
    settings.settingCount = 1;
    settings.pSettings = &setting;

    VkApplicationInfo app{.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "pizza2-native";
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo info{.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    if (validate) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        info.pNext = &settings;
        info.enabledLayerCount = 1;
        info.ppEnabledLayerNames = &kValidation;
    }
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    if (const VkResult r = create(&info, nullptr, &instance); r != VK_SUCCESS) {
        instance = VK_NULL_HANDLE;
        error = std::format("vkCreateInstance failed: VkResult {}", int(r));
        return VK_NULL_HANDLE;
    }
    dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NODELETE); // SDL closes the loader with the last Vulkan window
    return instance;
}

bool VulkanCanvas::create_surface(std::string& error) {
    vk_.GetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    if (!vk_.GetInstanceProcAddr) { error = SDL_GetError(); return false; }
    instance_ = shared_instance(vk_.GetInstanceProcAddr, error);
    if (!instance_) return false;
    if (!vk_.load_instance(instance_)) { error = "the Vulkan loader lacks core functions"; return false; }
    // Present only when the instance was created with validation.
    if (const auto make = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vk_.GetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"))) {
        VkDebugUtilsMessengerCreateInfoEXT messages{.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        messages.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messages.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        messages.pfnUserCallback = on_message;
        messages.pUserData = this;
        make(instance_, &messages, nullptr, &messenger_);
    }
    if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) { error = SDL_GetError(); return false; }
    return true;
}

bool VulkanCanvas::pick_device(bool allow_software, std::string& error) {
    uint32_t count = 0;
    vk_.EnumeratePhysicalDevices(instance_, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vk_.EnumeratePhysicalDevices(instance_, &count, gpus.data());
    int best = -1;
    std::string refused;
    for (VkPhysicalDevice gpu : gpus) {
        VkPhysicalDeviceProperties p;
        vk_.GetPhysicalDeviceProperties(gpu, &p);
        const auto refuse = [&](const char* why) { refused += std::format("{}{}: {}", refused.empty() ? "" : ", ", p.deviceName, why); };
        if (p.apiVersion < VK_API_VERSION_1_2) { refuse("older than Vulkan 1.2"); continue; }
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU && !allow_software) { refuse("software renderer"); continue; }
        VkPhysicalDeviceFeatures2 features{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        vk_.GetPhysicalDeviceFeatures2(gpu, &features);
        if (!features.features.dualSrcBlend) { refuse("no dual-source blending"); continue; }
        uint32_t n = 0;
        vk_.GetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vk_.GetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
        uint32_t family = 0;
        for (; family < n; ++family) {
            VkBool32 shows = VK_FALSE;
            vk_.GetPhysicalDeviceSurfaceSupportKHR(gpu, family, surface_, &shows);
            if (shows && families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) break;
        }
        if (family == n) { refuse("cannot show pictures in this window"); continue; }
        const int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                          : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1;
        if (score <= best) continue;
        best = score;
        gpu_ = gpu;
        properties_ = p;
        family_ = family;
        timestamp_bits_ = families[family].timestampValidBits;
    }
    if (best < 0) error = refused.empty() ? "no Vulkan device" : refused;
    return best >= 0;
}

bool VulkanCanvas::create_device(std::string& error) {
    uint32_t count = 0;
    vk_.EnumerateDeviceExtensionProperties(gpu_, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> available(count);
    vk_.EnumerateDeviceExtensionProperties(gpu_, nullptr, &count, available.data());
    const auto has = [&](const char* name) { return std::ranges::any_of(available, [name](const auto& e) { return !std::strcmp(e.extensionName, name); }); };

    VkPhysicalDeviceDynamicRenderingFeaturesKHR dynamic{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR};
    std::vector<const char*> extensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (has(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) && !env_set("PC2_VK_RENDER_PASSES")) {
        VkPhysicalDeviceFeatures2 features{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &dynamic;
        vk_.GetPhysicalDeviceFeatures2(gpu_, &features);
        dynamic_rendering_ = dynamic.dynamicRendering;
        if (dynamic_rendering_) extensions.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
    }
    const float priority = 1;
    VkDeviceQueueCreateInfo queue{.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue.queueFamilyIndex = family_;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkPhysicalDeviceFeatures features{};
    features.dualSrcBlend = VK_TRUE;
    VkPhysicalDeviceFeatures2 offered{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    vk_.GetPhysicalDeviceFeatures2(gpu_, &offered);
    features.textureCompressionBC = offered.features.textureCompressionBC;
    takes_[0] = takes_[1] = features.textureCompressionBC;
    VkDeviceCreateInfo info{.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    info.pNext = dynamic_rendering_ ? &dynamic : nullptr;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    info.pEnabledFeatures = &features;
    if (const VkResult r = vk_.CreateDevice(gpu_, &info, nullptr, &device_); r != VK_SUCCESS) {
        device_ = VK_NULL_HANDLE;
        error = std::format("vkCreateDevice failed: VkResult {}", int(r));
        return false;
    }
    if (!vk_.load_device(device_)) {
        device_ = VK_NULL_HANDLE; // cannot even be destroyed
        error = "the Vulkan driver lacks core functions";
        return false;
    }
    if (dynamic_rendering_) {
        vk_.CmdBeginRendering = reinterpret_cast<PFN_vkCmdBeginRenderingKHR>(vk_.GetDeviceProcAddr(device_, "vkCmdBeginRenderingKHR"));
        vk_.CmdEndRendering = reinterpret_cast<PFN_vkCmdEndRenderingKHR>(vk_.GetDeviceProcAddr(device_, "vkCmdEndRenderingKHR"));
    }
    vk_.GetDeviceQueue(device_, family_, 0, &queue_);

    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vk_.GetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vk_.GetDeviceProcAddr;
    VmaAllocatorCreateInfo allocator{};
    allocator.physicalDevice = gpu_;
    allocator.device = device_;
    allocator.instance = instance_;
    allocator.vulkanApiVersion = VK_API_VERSION_1_2;
    allocator.pVulkanFunctions = &functions;
    allocator.preferredLargeHeapBlockSize = kMemoryBlock;
    if (vmaCreateAllocator(&allocator, &allocator_) != VK_SUCCESS) { error = "no Vulkan memory allocator"; return false; }
    stats_.largest_texture = properties_.limits.maxImageDimension2D;
    const VkPhysicalDeviceMemoryProperties* memory = nullptr;
    vmaGetMemoryProperties(allocator_, &memory);
    for (uint32_t i = 0; i < memory->memoryHeapCount; ++i)
        if (memory->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) stats_.memory_bytes = std::max<uint64_t>(stats_.memory_bytes, memory->memoryHeaps[i].size);
    return true;
}

bool VulkanCanvas::create_objects(std::string& error) {
    error = "Vulkan objects could not be created";
    VkSamplerCreateInfo sampler{.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.maxLod = VK_LOD_CLAMP_NONE;
    if (!check(vk_.CreateSampler(device_, &sampler, nullptr, &sampler_), "vkCreateSampler")) return false;

    const VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kImageSlots, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo set{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = 2;
    set.pBindings = bindings;
    if (!check(vk_.CreateDescriptorSetLayout(device_, &set, nullptr, &set_layout_), "vkCreateDescriptorSetLayout")) return false;
    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, 8};
    VkPipelineLayoutCreateInfo layout{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set_layout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    if (!check(vk_.CreatePipelineLayout(device_, &layout, nullptr, &pipeline_layout_), "vkCreatePipelineLayout")) return false;
    VkShaderModuleCreateInfo module{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module.codeSize = sizeof kVertexSpirv;
    module.pCode = kVertexSpirv;
    if (!check(vk_.CreateShaderModule(device_, &module, nullptr, &vertex_), "vkCreateShaderModule")) return false;
    module.codeSize = sizeof kFragmentSpirv;
    module.pCode = kFragmentSpirv;
    if (!check(vk_.CreateShaderModule(device_, &module, nullptr, &fragment_), "vkCreateShaderModule")) return false;
    if (!target_for(kImageFormat)) return false;

    for (Slot& s : slots_) {
        VkCommandPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool.queueFamilyIndex = family_;
        if (!check(vk_.CreateCommandPool(device_, &pool, nullptr, &s.pool), "vkCreateCommandPool")) return false;
        VkCommandBufferAllocateInfo buffers{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        buffers.commandPool = s.pool;
        buffers.commandBufferCount = 3;
        VkCommandBuffer made[3];
        if (!check(vk_.AllocateCommandBuffers(device_, &buffers, made), "vkAllocateCommandBuffers")) return false;
        s.early = made[0];
        s.main = made[1];
        s.window = made[2];
        const VkFenceCreateInfo fence{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        const VkSemaphoreCreateInfo semaphore{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (!check(vk_.CreateFence(device_, &fence, nullptr, &s.done), "vkCreateFence") ||
            !check(vk_.CreateSemaphore(device_, &semaphore, nullptr, &s.acquired), "vkCreateSemaphore")) return false;
        if (timestamp_bits_) {
            VkQueryPoolCreateInfo queries{.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            queries.queryType = VK_QUERY_TYPE_TIMESTAMP;
            queries.queryCount = 4;
            if (!check(vk_.CreateQueryPool(device_, &queries, nullptr, &s.queries), "vkCreateQueryPool")) return false;
        }
    }
    auto blank = make_image(1, 1, 1, Use::Texture);
    if (!blank) return false;
    blank_.reset(static_cast<VulkanImage*>(blank.release()));
    clear_image(*blank_);
    if (lost_) return false;
    error.clear();
    return true;
}

bool VulkanCanvas::init(bool allow_software, std::string& error) {
    if (!create_surface(error) || !pick_device(allow_software, error) || !create_device(error) || !create_objects(error)) return false;
    VkPhysicalDeviceDriverProperties driver{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p.pNext = &driver;
    vk_.GetPhysicalDeviceProperties2(gpu_, &p);
    stats_.backend = "vulkan";
    stats_.device = std::format("{}, {} {}", properties_.deviceName, driver.driverName, driver.driverInfo);
    return true;
}

VulkanCanvas::Target* VulkanCanvas::target_for(VkFormat format) {
    for (Target& t : targets_) if (t.format == format) return &t;
    Target t{.format = format};
    if (!dynamic_rendering_) {
        for (int clear = 0; clear < 2; ++clear) {
            VkAttachmentDescription attachment{};
            attachment.format = format;
            attachment.samples = VK_SAMPLE_COUNT_1_BIT;
            attachment.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            attachment.initialLayout = attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            const VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            VkSubpassDescription subpass{};
            subpass.colorAttachmentCount = 1;
            subpass.pColorAttachments = &color;
            VkRenderPassCreateInfo pass{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
            pass.attachmentCount = 1;
            pass.pAttachments = &attachment;
            pass.subpassCount = 1;
            pass.pSubpasses = &subpass;
            if (!check(vk_.CreateRenderPass(device_, &pass, nullptr, &t.passes[clear]), "vkCreateRenderPass")) return nullptr;
        }
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (auto& s : stages) { s.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; s.pName = "main"; }
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex_;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment_;
    const VkVertexInputBindingDescription binding{0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, rect)},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, map)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, bounds)},
        {3, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, tint)},
        {4, 0, VK_FORMAT_R32G32B32_UINT, offsetof(Instance, mode)}};
    VkPipelineVertexInputStateCreateInfo input{.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 5;
    input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    VkPipelineViewportStateCreateInfo viewport{.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    const VkPipelineColorBlendAttachmentState blend{VK_TRUE, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC1_COLOR, VK_BLEND_OP_ADD,
                                                    VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, 0xf};
    VkPipelineColorBlendStateCreateInfo blends{.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blends.attachmentCount = 1;
    blends.pAttachments = &blend;
    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkPipelineRenderingCreateInfoKHR rendering{.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &format;
    VkGraphicsPipelineCreateInfo info{.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = dynamic_rendering_ ? &rendering : nullptr;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pColorBlendState = &blends;
    info.pDynamicState = &dynamic;
    info.layout = pipeline_layout_;
    info.renderPass = t.passes[0];
    if (!check(vk_.CreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &t.pipeline), "vkCreateGraphicsPipelines")) return nullptr;
    return &targets_.emplace_back(t);
}

VulkanCanvas::~VulkanCanvas() {
    if (device_) {
        vk_.DeviceWaitIdle(device_);
        drop_images();
        if (blank_) destroy_now(*blank_);
        destroy_swapchain();
        for (Slot& s : slots_) {
            for (auto& i : s.garbage) destroy_now(*i);
            for (VkDescriptorPool p : s.descriptor_pools) vk_.DestroyDescriptorPool(device_, p, nullptr);
            vk_.DestroyQueryPool(device_, s.queries, nullptr);
            vk_.DestroySemaphore(device_, s.acquired, nullptr);
            vk_.DestroyFence(device_, s.done, nullptr);
            vk_.DestroyCommandPool(device_, s.pool, nullptr);
        }
        for (Chunk& c : chunks_) if (c.buffer) vmaDestroyBuffer(allocator_, c.buffer, c.memory);
        for (Target& t : targets_) {
            vk_.DestroyPipeline(device_, t.pipeline, nullptr);
            for (VkRenderPass p : t.passes) vk_.DestroyRenderPass(device_, p, nullptr);
        }
        vk_.DestroyShaderModule(device_, vertex_, nullptr);
        vk_.DestroyShaderModule(device_, fragment_, nullptr);
        vk_.DestroyPipelineLayout(device_, pipeline_layout_, nullptr);
        vk_.DestroyDescriptorSetLayout(device_, set_layout_, nullptr);
        vk_.DestroySampler(device_, sampler_, nullptr);
        if (allocator_) vmaDestroyAllocator(allocator_);
        vk_.DestroyDevice(device_, nullptr);
    }
    if (!instance_) return;
    if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
    if (messenger_) {
        const auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vk_.GetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        destroy(instance_, messenger_, nullptr);
    }
}

// ---------------------------------------------------------------------------------------------------- images and memory

bool VulkanCanvas::create_target_view(VulkanImage& i, VkFormat format, bool grey) {
    VkImageViewCreateInfo view{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = i.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    if (grey) view.components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE};
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    return check(vk_.CreateImageView(device_, &view, nullptr, &i.view), "vkCreateImageView");
}

std::unique_ptr<Image> VulkanCanvas::make_image(int w, int h, int levels, Use use) {
    const bool target = use == Use::Target;
    const auto blocks = blocks_of(use);
    const VkFormat format = blocks ? kBlockFormats[size_t(*blocks)] : use == Use::Grey ? VK_FORMAT_R8_UNORM : kImageFormat;
    if (uint32_t(std::max(w, h)) > properties_.limits.maxImageDimension2D) {
        log::error(Cat::Renderer, "an image of {}x{} exceeds the limit of {}", w, h, properties_.limits.maxImageDimension2D);
        return nullptr;
    }
    auto i = std::make_unique<VulkanImage>();
    i->w = w;
    i->h = h;
    i->levels = levels;
    VkImageCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {uint32_t(w), uint32_t(h), 1};
    info.mipLevels = uint32_t(levels);
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!blocks) info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (target) info.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    VmaAllocationCreateInfo memory{};
    memory.usage = VMA_MEMORY_USAGE_AUTO;
    if (target || size_t(w) * size_t(h) * (blocks || use == Use::Grey ? 1 : 4) >= kOwnMemory) memory.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    VmaAllocationInfo got{};
    if (!check(vmaCreateImage(allocator_, &info, &memory, &i->image, &i->memory, &got), "vmaCreateImage")) return nullptr;
    i->bytes = got.size;
    bool ok = create_target_view(*i, format, use == Use::Grey);
    if (ok && target && !dynamic_rendering_) {
        VkFramebufferCreateInfo framebuffer{.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        framebuffer.renderPass = target_for(kImageFormat)->passes[0];
        framebuffer.attachmentCount = 1;
        framebuffer.pAttachments = &i->view;
        framebuffer.width = uint32_t(w);
        framebuffer.height = uint32_t(h);
        framebuffer.layers = 1;
        ok = check(vk_.CreateFramebuffer(device_, &framebuffer, nullptr, &i->framebuffer), "vkCreateFramebuffer");
    }
    stats_.texture_bytes += i->bytes;
    if (!ok) { destroy_now(*i); return nullptr; }
    return i;
}

void VulkanCanvas::destroy_now(VulkanImage& i) {
    vk_.DestroyFramebuffer(device_, i.framebuffer, nullptr);
    vk_.DestroyImageView(device_, i.view, nullptr);
    if (i.memory) vmaDestroyImage(allocator_, i.image, i.memory);
    stats_.texture_bytes -= i.bytes;
}

void VulkanCanvas::release_image(std::unique_ptr<Image> image) {
    // The slot last submitted (or being recorded) is the newest work that can use the image; its fence covers older work.
    slot().garbage.emplace_back(static_cast<VulkanImage*>(image.release()));
}

Stream VulkanCanvas::stream(size_t bytes) {
    if (!start()) return {};
    Slot& s = slot();
    if (s.chunks.empty() || chunks_[s.chunks.back()].used + bytes > chunks_[s.chunks.back()].size) {
        // On the card as long as there is not too much: a town that opens needs 100 MiB for a moment, which would stay there for seconds.
        VkDeviceSize on_card = 0;
        for (const Chunk& c : chunks_) if (c.on_card) on_card += c.size;
        const bool more = on_card + std::max<VkDeviceSize>(bytes, kChunkBytes) <= kStreamOnCard;
        // The one used last, so that the others stay idle and can be given back.
        const auto find = [&](bool card) { return std::ranges::find_if(free_chunks_.rbegin(), free_chunks_.rend(), [&](uint32_t c) { return chunks_[c].size >= bytes && chunks_[c].on_card == card; }); };
        auto it = find(true);
        if (it == free_chunks_.rend() && !more) it = find(false);
        if (it != free_chunks_.rend()) {
            s.chunks.push_back(*it);
            free_chunks_.erase(std::next(it).base());
        } else {
            VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            info.size = std::max(bytes, kChunkBytes);
            info.usage = kChunkUsage;
            VmaAllocationCreateInfo memory{};
            memory.usage = more ? VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE : VMA_MEMORY_USAGE_AUTO_PREFER_HOST; // host-visible video memory where it exists
            memory.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            memory.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT; // else one piece would keep a whole block of them alive
            memory.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            Chunk c;
            VmaAllocationInfo got{};
            if (info.size > properties_.limits.maxStorageBufferRange ||
                !check(vmaCreateBuffer(allocator_, &info, &memory, &c.buffer, &c.memory, &got), "vmaCreateBuffer")) return {};
            c.data = static_cast<std::byte*>(got.pMappedData);
            c.size = info.size;
            c.on_card = more;
            const auto entry = std::ranges::find(chunks_, VkDeviceSize(0), &Chunk::size);
            s.chunks.push_back(uint32_t(entry - chunks_.begin()));
            if (entry == chunks_.end()) chunks_.push_back(c);
            else *entry = c;
        }
    }
    Chunk& c = chunks_[s.chunks.back()];
    const Stream out{c.data + c.used, s.chunks.back() + 1, uint32_t(c.used)};
    c.used = std::min(c.size, (c.used + bytes + 63) & ~VkDeviceSize(63));
    return out;
}

void VulkanCanvas::transition(VkCommandBuffer cb, VulkanImage& i, VkImageLayout layout, VkPipelineStageFlags stage,
                              VkAccessFlags access, bool discard) {
    if (i.layout == layout && !((i.access | access) & kWrites)) { // reads after reads
        if ((i.stage & stage) == stage && (i.access & access) == access) return;
    }
    VkImageMemoryBarrier b{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = i.access & kWrites;
    b.dstAccessMask = access;
    b.oldLayout = discard ? VK_IMAGE_LAYOUT_UNDEFINED : i.layout;
    b.newLayout = layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = i.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    vk_.CmdPipelineBarrier(cb, i.stage, stage, 0, 0, nullptr, 0, nullptr, 1, &b);
    i.layout = layout;
    i.stage = stage;
    i.access = access;
}

void VulkanCanvas::copy_to_image(Image& image, int level, Rect r, const Stream& s) {
    auto& i = static_cast<VulkanImage&>(image);
    const VkCommandBuffer cb = transfer_commands(i);
    transition(cb, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, !i.defined);
    VkBufferImageCopy copy{};
    copy.bufferOffset = s.offset;
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(level), 0, 1};
    copy.imageOffset = {r.x, r.y, 0};
    copy.imageExtent = {uint32_t(r.w), uint32_t(r.h), 1};
    vk_.CmdCopyBufferToImage(cb, chunks_[s.buffer - 1].buffer, i.image, i.layout, 1, &copy);
}

void VulkanCanvas::clear_image(Image& image) {
    if (!start()) return;
    auto& i = static_cast<VulkanImage&>(image);
    const VkCommandBuffer cb = transfer_commands(i);
    transition(cb, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, true);
    const VkClearColorValue zero{};
    const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    vk_.CmdClearColorImage(cb, i.image, i.layout, &zero, 1, &all);
    i.defined = true;
}

void VulkanCanvas::build_mips(Image& image) {
    if (!start()) return;
    auto& i = static_cast<VulkanImage&>(image);
    const VkCommandBuffer cb = transfer_commands(i);
    transition(cb, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkImageMemoryBarrier b{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = i.image;
    for (int level = 0; level < i.levels; ++level) {
        if (level) {
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(level - 1), 0, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(level), 0, 1};
            blit.srcOffsets[1] = {std::max(i.w >> (level - 1), 1), std::max(i.h >> (level - 1), 1), 1};
            blit.dstOffsets[1] = {std::max(i.w >> level, 1), std::max(i.h >> level, 1), 1};
            vk_.CmdBlitImage(cb, i.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, i.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                             VK_FILTER_LINEAR);
        }
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(level), 1, 0, 1};
        vk_.CmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    i.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    i.stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    i.access = VK_ACCESS_TRANSFER_READ_BIT;
}

// ---------------------------------------------------------------------------------------------------- frames

bool VulkanCanvas::wait(VkFence fence) {
    for (int second = 0; second < 10; ++second) {
        const VkResult r = vk_.WaitForFences(device_, 1, &fence, VK_TRUE, 1'000'000'000);
        if (r != VK_TIMEOUT) return check(r, "vkWaitForFences");
    }
    log::error(Cat::Renderer, "the GPU did not finish a frame within 10 s");
    lost_ = true;
    return false;
}

void VulkanCanvas::recycle(Slot& s) {
    if (s.submitted && s.queries) {
        uint64_t t[4]{};
        const uint32_t count = s.presented ? 4 : 2;
        if (vk_.GetQueryPoolResults(device_, s.queries, 0, count, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            const uint64_t mask = timestamp_bits_ >= 64 ? ~0ull : (1ull << timestamp_bits_) - 1;
            const uint64_t ticks = ((t[1] - t[0]) & mask) + ((t[3] - t[2]) & mask);
            stats_.gpu_ms = double(ticks) * double(properties_.limits.timestampPeriod) * 1e-6;
        }
    }
    s.submitted = false;
    for (auto& i : s.garbage) destroy_now(*i);
    s.garbage.clear();
    for (uint32_t c : s.chunks) {
        chunks_[c].used = 0;
        chunks_[c].frame = frame_;
        free_chunks_.push_back(c);
    }
    s.chunks.clear();
    std::erase_if(free_chunks_, [this](uint32_t c) {
        if (frame_ - chunks_[c].frame <= kIdleFrames) return false;
        vmaDestroyBuffer(allocator_, chunks_[c].buffer, chunks_[c].memory);
        chunks_[c] = {};
        return true;
    });
    for (size_t p = 0; p < s.pools_used; ++p) vk_.ResetDescriptorPool(device_, s.descriptor_pools[p], 0);
    s.pools_used = 0;
    s.sets_left = 0;
}

bool VulkanCanvas::start() {
    if (lost_) return false;
    if (recording_) return true;
    const uint32_t next = (slot_index_ + 1) % kSlots;
    Slot& s = slots_[next];
    if (s.submitted && !wait(s.done)) return false;
    slot_index_ = next;
    recycle(s);
    vk_.ResetCommandPool(device_, s.pool, 0);
    VkCommandBufferBeginInfo begin{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (!check(vk_.BeginCommandBuffer(s.early, &begin), "vkBeginCommandBuffer") ||
        !check(vk_.BeginCommandBuffer(s.main, &begin), "vkBeginCommandBuffer")) return false;
    if (s.queries) {
        vk_.CmdResetQueryPool(s.early, s.queries, 0, 4);
        vk_.CmdWriteTimestamp(s.early, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, s.queries, 0);
    }
    recording_ = true;
    return true;
}

void VulkanCanvas::finish_frame(bool present) {
    Slot& s = slot();
    if (s.queries) vk_.CmdWriteTimestamp(s.main, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s.queries, 1);
    vk_.EndCommandBuffer(s.early);
    vk_.EndCommandBuffer(s.main);
    const VkCommandBuffer layers[] = {s.early, s.main};
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submits[2]{};
    submits[0].sType = submits[1].sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submits[0].commandBufferCount = 2;
    submits[0].pCommandBuffers = layers;
    if (present) { // separate, so that layer work never waits for the window
        submits[1].waitSemaphoreCount = submits[1].signalSemaphoreCount = submits[1].commandBufferCount = 1;
        submits[1].pWaitSemaphores = &s.acquired;
        submits[1].pWaitDstStageMask = &stage;
        submits[1].pCommandBuffers = &s.window;
        submits[1].pSignalSemaphores = &rendered_[image_index_];
    }
    vk_.ResetFences(device_, 1, &s.done);
    s.submitted = check(vk_.QueueSubmit(queue_, present ? 2 : 1, submits, s.done), "vkQueueSubmit");
    if (!s.submitted) lost_ = true; // recorded work is gone, so layers no longer hold what the caller expects
    s.presented = present;
    recording_ = false;
    ++frame_;
}

VkDescriptorSet VulkanCanvas::allocate_set() {
    constexpr uint32_t kSets = 64;
    Slot& s = slot();
    if (!s.sets_left) {
        if (s.pools_used == s.descriptor_pools.size()) {
            const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSets * kImageSlots},
                                                  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kSets}};
            VkDescriptorPoolCreateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            info.maxSets = kSets;
            info.poolSizeCount = 2;
            info.pPoolSizes = sizes;
            VkDescriptorPool pool;
            if (!check(vk_.CreateDescriptorPool(device_, &info, nullptr, &pool), "vkCreateDescriptorPool")) return VK_NULL_HANDLE;
            s.descriptor_pools.push_back(pool);
        }
        ++s.pools_used;
        s.sets_left = kSets;
    }
    VkDescriptorSetAllocateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    info.descriptorPool = s.descriptor_pools[s.pools_used - 1];
    info.descriptorSetCount = 1;
    info.pSetLayouts = &set_layout_;
    VkDescriptorSet set;
    if (!check(vk_.AllocateDescriptorSets(device_, &info, &set), "vkAllocateDescriptorSets")) return VK_NULL_HANDLE;
    --s.sets_left;
    return set;
}

void VulkanCanvas::record(VkCommandBuffer cb, const Pass& pass, VulkanImage& target, VkFormat format) {
    const Stream instances = stream(std::max<size_t>(pass.instances.size(), 1) * sizeof(Instance));
    if (!instances.data) return;
    std::ranges::copy(pass.instances, reinterpret_cast<Instance*>(instances.data));
    const VkBuffer instance_buffer = chunks_[instances.buffer - 1].buffer;

    const auto sample = [&](VulkanImage& i) {
        transition(cb, i, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        i.frame = frame_;
    };
    sample(*blank_);
    for (const Batch& b : pass.batches)
        for (uint32_t n = 0; n < b.image_count; ++n) sample(static_cast<VulkanImage&>(*b.images[n]));
    transition(cb, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, pass.clear);
    target.frame = frame_;

    const VkRect2D area{{0, 0}, {uint32_t(pass.w), uint32_t(pass.h)}};
    const VkClearValue black{.color = {.float32 = {0, 0, 0, 1}}};
    const Target* kind = target_for(format);
    if (dynamic_rendering_) {
        VkRenderingAttachmentInfoKHR color{.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR};
        color.imageView = target.view;
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = pass.clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue = black;
        VkRenderingInfoKHR info{.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR};
        info.renderArea = area;
        info.layerCount = 1;
        info.colorAttachmentCount = 1;
        info.pColorAttachments = &color;
        vk_.CmdBeginRendering(cb, &info);
    } else {
        VkRenderPassBeginInfo info{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        info.renderPass = kind->passes[pass.clear];
        info.framebuffer = target.framebuffer;
        info.renderArea = area;
        info.clearValueCount = 1;
        info.pClearValues = &black;
        vk_.CmdBeginRenderPass(cb, &info, VK_SUBPASS_CONTENTS_INLINE);
    }
    if (!pass.batches.empty()) {
        const VkViewport viewport{0, 0, float(pass.w), float(pass.h), 0, 1};
        vk_.CmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, kind->pipeline);
        vk_.CmdSetViewport(cb, 0, 1, &viewport);
        vk_.CmdSetScissor(cb, 0, 1, &area);
        const float pixel_to_ndc[] = {2.f / float(pass.w), 2.f / float(pass.h)};
        vk_.CmdPushConstants(cb, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof pixel_to_ndc, pixel_to_ndc);
        const VkDeviceSize offset = instances.offset;
        vk_.CmdBindVertexBuffers(cb, 0, 1, &instance_buffer, &offset);
    }
    for (const Batch& b : pass.batches) {
        const VkDescriptorSet set = allocate_set();
        if (!set) break;
        VkDescriptorImageInfo images[kImageSlots];
        for (uint32_t n = 0; n < kImageSlots; ++n)
            images[n] = {sampler_, n < b.image_count ? static_cast<VulkanImage&>(*b.images[n]).view : blank_->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorBufferInfo pixels{b.stream ? chunks_[b.stream - 1].buffer : instance_buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = writes[1].dstSet = set;
        writes[0].descriptorCount = kImageSlots;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[0].pImageInfo = images;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &pixels;
        vk_.UpdateDescriptorSets(device_, 2, writes, 0, nullptr);
        vk_.CmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &set, 0, nullptr);
        vk_.CmdDraw(cb, 4, b.count, 0, b.first);
    }
    if (dynamic_rendering_) vk_.CmdEndRendering(cb);
    else vk_.CmdEndRenderPass(cb);
}

void VulkanCanvas::render(const Pass& pass) {
    if (start()) record(slot().main, pass, static_cast<VulkanImage&>(*pass.target), kImageFormat);
}

bool VulkanCanvas::read_image(Image& image, uint32_t* rgba) {
    if (!start()) return false;
    auto& i = static_cast<VulkanImage&>(image);
    VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = VkDeviceSize(i.w) * VkDeviceSize(i.h) * 4;
    info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo memory{};
    memory.usage = VMA_MEMORY_USAGE_AUTO;
    memory.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer buffer;
    VmaAllocation allocation;
    VmaAllocationInfo got{};
    if (!check(vmaCreateBuffer(allocator_, &info, &memory, &buffer, &allocation, &got), "vmaCreateBuffer")) return false;
    const VkCommandBuffer cb = slot().main;
    transition(cb, i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    i.frame = frame_;
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {uint32_t(i.w), uint32_t(i.h), 1};
    vk_.CmdCopyImageToBuffer(cb, i.image, i.layout, buffer, 1, &copy);
    VkBufferMemoryBarrier b{.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = buffer;
    b.size = VK_WHOLE_SIZE;
    vk_.CmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &b, 0, nullptr);
    finish_frame(false);
    const bool ok = !lost_ && wait(slot().done);
    if (ok) {
        vmaInvalidateAllocation(allocator_, allocation, 0, VK_WHOLE_SIZE);
        std::memcpy(rgba, got.pMappedData, info.size);
        vmaDestroyBuffer(allocator_, buffer, allocation);
    }
    return ok;
}

// ---------------------------------------------------------------------------------------------------- window

void VulkanCanvas::destroy_swapchain() {
    for (auto& i : swapchain_images_) destroy_now(*i);
    swapchain_images_.clear();
    for (VkSemaphore s : rendered_) vk_.DestroySemaphore(device_, s, nullptr);
    rendered_.clear();
    if (swapchain_) vk_.DestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

bool VulkanCanvas::create_swapchain(int w, int h) {
    VkSurfaceCapabilitiesKHR caps;
    VkResult r = vk_.GetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surface_, &caps);
    if (r == VK_ERROR_SURFACE_LOST_KHR) {
        vk_.DeviceWaitIdle(device_);
        destroy_swapchain();
        SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
        if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) { // nothing to show on until the caller starts over
            log::error(Cat::Renderer, "the window surface is gone: {}", SDL_GetError());
            lost_ = true;
            return false;
        }
        r = vk_.GetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surface_, &caps);
    }
    if (!check(r, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR")) return false;
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)
        extent = {std::clamp(uint32_t(w), caps.minImageExtent.width, caps.maxImageExtent.width),
                  std::clamp(uint32_t(h), caps.minImageExtent.height, caps.maxImageExtent.height)};
    if (!extent.width || !extent.height) return false; // minimised

    uint32_t count = 0;
    vk_.GetPhysicalDeviceSurfaceFormatsKHR(gpu_, surface_, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vk_.GetPhysicalDeviceSurfaceFormatsKHR(gpu_, surface_, &count, formats.data());
    VkSurfaceFormatKHR format{};
    // UNORM: the shader's values reach the display unchanged.
    for (const VkFormat want : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_A8B8G8R8_UNORM_PACK32,
                                VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_A2R10G10B10_UNORM_PACK32}) {
        const auto it = std::ranges::find_if(formats, [want](const auto& f) { return f.format == want && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR; });
        if (it != formats.end()) { format = *it; break; }
    }
    if (format.format == VK_FORMAT_UNDEFINED) {
        log::error(Cat::Renderer, "the window offers no plain RGB format");
        lost_ = true;
        return false;
    }
    vk_.GetPhysicalDeviceSurfacePresentModesKHR(gpu_, surface_, &count, nullptr);
    std::vector<VkPresentModeKHR> modes(count);
    vk_.GetPhysicalDeviceSurfacePresentModesKHR(gpu_, surface_, &count, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync_)
        for (const VkPresentModeKHR want : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR})
            if (std::ranges::contains(modes, want)) { mode = want; break; }

    uint32_t images = std::max(caps.minImageCount, mode == VK_PRESENT_MODE_MAILBOX_KHR ? 4u : 3u);
    if (caps.maxImageCount) images = std::min(images, caps.maxImageCount);
    vk_.DeviceWaitIdle(device_);
    VkSwapchainCreateInfoKHR info{.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = surface_;
    info.minImageCount = images;
    info.imageFormat = format.format;
    info.imageColorSpace = format.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                                                                                          : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    info.presentMode = mode;
    info.clipped = VK_TRUE;
    info.oldSwapchain = swapchain_;
    VkSwapchainKHR made = VK_NULL_HANDLE;
    r = vk_.CreateSwapchainKHR(device_, &info, nullptr, &made);
    destroy_swapchain();
    if (!check(r, "vkCreateSwapchainKHR")) return false;
    swapchain_ = made;
    swapchain_format_ = format.format;
    const Target* target = target_for(swapchain_format_);
    if (!target) { lost_ = true; return false; }
    vk_.GetSwapchainImagesKHR(device_, swapchain_, &count, nullptr);
    std::vector<VkImage> handles(count);
    vk_.GetSwapchainImagesKHR(device_, swapchain_, &count, handles.data());
    for (VkImage handle : handles) {
        auto i = std::make_unique<VulkanImage>();
        i->image = handle;
        i->w = int(extent.width);
        i->h = int(extent.height);
        bool ok = create_target_view(*i, swapchain_format_);
        if (ok && !dynamic_rendering_) {
            VkFramebufferCreateInfo framebuffer{.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            framebuffer.renderPass = target->passes[0];
            framebuffer.attachmentCount = 1;
            framebuffer.pAttachments = &i->view;
            framebuffer.width = extent.width;
            framebuffer.height = extent.height;
            framebuffer.layers = 1;
            ok = check(vk_.CreateFramebuffer(device_, &framebuffer, nullptr, &i->framebuffer), "vkCreateFramebuffer");
        }
        swapchain_images_.push_back(std::move(i));
        const VkSemaphoreCreateInfo semaphore{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore s = VK_NULL_HANDLE;
        ok = ok && check(vk_.CreateSemaphore(device_, &semaphore, nullptr, &s), "vkCreateSemaphore");
        rendered_.push_back(s);
        if (!ok) { destroy_swapchain(); return false; }
    }
    asked_w_ = w;
    asked_h_ = h;
    swapchain_stale_ = false;
    log::debug(Cat::Renderer, "swapchain {}x{}, {} images, format {}, present mode {}", extent.width, extent.height, count, int(format.format), int(mode));
    return true;
}

bool VulkanCanvas::begin_present(int& w, int& h) {
    int pixel_w = 0, pixel_h = 0;
    window_size(pixel_w, pixel_h);
    // SDL_WINDOW_MINIMIZED is not consulted: on Wayland SDL 3.4 leaves it set after the window is back.
    if (SDL_GetWindowFlags(window_) & SDL_WINDOW_HIDDEN || pixel_w <= 0 || pixel_h <= 0) return false;
    if (!start()) return false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (pixel_w != asked_w_ || pixel_h != asked_h_) suboptimal_seen_ = false;
        if ((!swapchain_ || swapchain_stale_ || pixel_w != asked_w_ || pixel_h != asked_h_) && !create_swapchain(pixel_w, pixel_h)) return false;
        const VkResult r = [&] {
            const ScreenWait wait(stats_);
            return vk_.AcquireNextImageKHR(device_, swapchain_, kAcquireTimeout, slot().acquired, VK_NULL_HANDLE, &image_index_);
        }();
        if (r == VK_TIMEOUT || r == VK_NOT_READY) return false;
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) { swapchain_stale_ = true; continue; }
        if (!check(r, "vkAcquireNextImageKHR")) return false;
        w = swapchain_images_[image_index_]->w;
        h = swapchain_images_[image_index_]->h;
        return true;
    }
    return false; // the window is changing faster than it can be followed; the next frame tries again
}

void VulkanCanvas::end_present(const Pass& pass) {
    Slot& s = slot();
    VkCommandBufferBeginInfo begin{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk_.BeginCommandBuffer(s.window, &begin);
    VulkanImage& target = *swapchain_images_[image_index_];
    target.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    target.stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; // where the acquire semaphore is waited for
    target.access = 0;
    if (s.queries) vk_.CmdWriteTimestamp(s.window, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, s.queries, 2);
    record(s.window, pass, target, swapchain_format_);
    transition(s.window, target, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
    if (s.queries) vk_.CmdWriteTimestamp(s.window, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s.queries, 3);
    vk_.EndCommandBuffer(s.window);
    finish_frame(true);
    if (lost_) return;
    VkPresentInfoKHR info{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &rendered_[image_index_];
    info.swapchainCount = 1;
    info.pSwapchains = &swapchain_;
    info.pImageIndices = &image_index_;
    const VkResult r = [&] {
        const ScreenWait wait(stats_);
        return vk_.QueuePresentKHR(queue_, &info);
    }();
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) swapchain_stale_ = true;
    else if (r == VK_SUBOPTIMAL_KHR) { // some drivers report this forever: rebuild once per size
        swapchain_stale_ |= !suboptimal_seen_;
        suboptimal_seen_ = true;
    } else check(r, "vkQueuePresentKHR");
}
} // namespace

std::unique_ptr<Canvas> make_vulkan_canvas(SDL_Window* window, bool vsync, bool allow_software, std::string& error) {
    auto canvas = std::make_unique<VulkanCanvas>(window, vsync);
    if (!canvas->init(allow_software, error)) return nullptr;
    return canvas;
}
} // namespace pc2::render
