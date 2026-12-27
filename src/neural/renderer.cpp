#include "neural/renderer.h"
#include "neural/workers.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <stdio.h>
#include <string.h>

namespace {
const uint32_t FLAT_SPV[] = {
#include "flat.spv.inc"
};
const uint32_t MATERIAL_SPV[] = {
#include "material.spv.inc"
};
const uint32_t COMPOSE_SPV[] = {
#include "compose.spv.inc"
};

// Kept the same as in shaders/common.glsl
struct Params {
    float palette[16][4];
    int32_t size[2];
    int32_t smoothing;
    int32_t neural;
    float strength, texture, relief, light;
    float grain, compare;
    uint32_t seed;
    int32_t osd;
    int32_t layers;
    float time, motion;
    int32_t figures;
    float glow, keep;
    float spare[2];
    struct Layer {
        int32_t photoSize[2];
        int32_t start, slot, exact, dy, top, bottom;
        float palette[16][4], change[3][4];
    } layer[2];
    uint8_t text[320 * 200];
    uint8_t room[2][320 * 200];
};

void linear(const uint32_t *colours, float (*out)[4]) {
    for (int i = 0; i < 16; ++i) for (int k = 0; k < 4; ++k) {
        const float v = k == 3 ? 1.f : float(colours[i] >> (16 - 8 * k) & 255) / 255.f;
        out[i][k] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    }
}

struct Place {
    float corner[2], scale[2];
    int32_t file, spare[3];
};
struct File {
    int32_t kind, start, width, height;
    float change[3][4];
    int32_t levels;
    float shown;
    int32_t spare[2];
};
const size_t PAINT = size_t(768) << 20;          // bytes for painted figures on the card

// The game fades, flashes and turns day into night by changing its colours. What has been done to them as a whole, as
// a matrix and light added to it: from the colours when it was painted, those of now, and how much there is of each.
void change(const float (*was)[4], const float (*now)[4], const float *share, float (*out)[4], bool figure) {
    const float grey[3] = {0.2126f, 0.7152f, 0.0722f};
    float all = 0, x[3] = {}, y[3] = {}, gain[3], add[3], left = 0, there = 0, black = 0;
    for (int i = 0; i < 16; ++i) all += share[i] + 0.01f;
    for (int i = 0; i < 16; ++i) if (std::max({was[i][0], was[i][1], was[i][2]}) < 0.05f) black += (share[i] + 0.01f) / all;
    const auto weight = [&](int i) { return (share[i] + 0.01f) / all; };       // the others tell a little, too
    for (int i = 0; i < 16; ++i) for (int k = 0; k < 3; ++k) { x[k] += weight(i) * was[i][k]; y[k] += weight(i) * now[i][k]; }
    for (int k = 0; k < 3; ++k) {
        float xx = 1e-6f, xy = 0, square = 1e-6f, product = 0;
        for (int i = 0; i < 16; ++i) {
            xx += weight(i) * (was[i][k] - x[k]) * (was[i][k] - x[k]);
            xy += weight(i) * (was[i][k] - x[k]) * (now[i][k] - y[k]);
            square += weight(i) * was[i][k] * was[i][k];
            product += weight(i) * was[i][k] * now[i][k];
        }
        gain[k] = std::clamp(xy / xx, 0.f, 6.f);
        add[k] = y[k] - gain[k] * x[k];
        if (add[k] < 0) { add[k] = 0; gain[k] = std::clamp(product / square, 0.f, 6.f); }
        for (int i = 0; i < 16; ++i) {
            const float wrong = now[i][k] - gain[k] * was[i][k] - add[k];
            left += weight(i) * wrong * wrong;
            there += weight(i) * (now[i][k] - y[k]) * (now[i][k] - y[k]);
        }
    }
    // Black stone with a few lamps: when these turn from blue to white, it must not turn red
    if (figure && black > 0.4f) {
        const float least = std::max(std::min({gain[0], gain[1], gain[2]}), 0.05f);
        for (float &g : gain) g = std::min(g, least * 1.15f);
        for (float &light : add) light = 0;
        left = 0;
    }
    // Colours that have changed places altogether: what was painted is dyed, and only its light and dark are kept
    const float t = std::clamp((left / (there + 1e-5f) - 0.25f) / 0.35f, 0.f, 1.f), dye = t * t * (3 - 2 * t);
    const float light = grey[0] * x[0] + grey[1] * x[1] + grey[2] * x[2] + 0.002f;
    for (int k = 0; k < 3; ++k) {
        for (int j = 0; j < 3; ++j) out[k][j] = (j == k ? gain[k] * (1 - dye) : 0) + dye * y[k] * grey[j] / light;
        out[k][3] = add[k] * (1 - dye);
    }
}

void check(VkResult r, const char *what) {
    if (r < 0) throw std::runtime_error(std::string(what) + " failed (Vulkan error " + std::to_string(r) + ")");
}

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void *data = nullptr;
    VkDeviceSize size = 0;
};
struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE, all = VK_NULL_HANDLE;   // the first level, and every level
    uint32_t levels = 1;
};
}

struct Renderer::Impl {
    SDL_Window *window;
    std::string folder;
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkDevice device = VK_NULL_HANDLE;
    uint32_t family = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore acquired = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorPool descriptors = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkPipeline flat = VK_NULL_HANDLE, material = VK_NULL_HANDLE, compose = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D screen{};
    std::vector<VkImage> screens;
    std::vector<VkSemaphore> drawn;        // one for each screen image

    Buffer params, pixels, photoPixels, owners, places, files, paint;
    size_t painted = 0;                    // pixels used in paint
    std::vector<int> paintAt;              // where each file is in it; -1: not there
    const Photo *inSlot[2] = {};           // the two in photoPixels
    std::vector<uint8_t> pixelsThere, ownersThere;      // what is in pixels and owners
    float slotShare[2][16] = {};        // how much there is of each colour in it
    size_t slotPixels = 0;                 // room for each
    Image flatImage, frame, before, result;
    int width = 0, height = 0;
    bool hasPicture = false;

    std::string unsupported;               // why the network can never run here
    std::string failure;                   // why the last one did not start
    std::string note;
    std::unique_ptr<Network> network;
    int networkWidth = 0, networkHeight = 0, networkModel = -1;
    bool ran = false;

    uint32_t memoryType(uint32_t allowed, VkMemoryPropertyFlags want) {
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
            if ((allowed >> i & 1) && (memory.memoryTypes[i].propertyFlags & want) == want) return i;
        return UINT32_MAX;
    }

    VkDeviceMemory allocate(const VkMemoryRequirements &need, VkMemoryPropertyFlags best, VkMemoryPropertyFlags enough) {
        VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        info.allocationSize = need.size;
        VkDeviceMemory out = VK_NULL_HANDLE;
        for (VkMemoryPropertyFlags flags : {best, enough}) {
            info.memoryTypeIndex = memoryType(need.memoryTypeBits, flags);
            if (info.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(device, &info, nullptr, &out) == VK_SUCCESS) return out;
        }
        throw std::runtime_error("out of graphics memory; choose a lower resolution");
    }

    // toRead: for the processor to read, which is very slow from the card's own memory
    void make(Buffer &b, VkDeviceSize size, bool toRead = false) {
        drop(b);
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = size;
        info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        check(vkCreateBuffer(device, &info, nullptr, &b.buffer), "vkCreateBuffer");
        VkMemoryRequirements need;
        vkGetBufferMemoryRequirements(device, b.buffer, &need);
        const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        b.memory = allocate(need, host | (toRead ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), host);
        check(vkBindBufferMemory(device, b.buffer, b.memory, 0), "vkBindBufferMemory");
        check(vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &b.data), "vkMapMemory");
        b.size = size;
    }
    void drop(Buffer &b) {
        if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr);
        if (b.memory) vkFreeMemory(device, b.memory, nullptr);
        b = Buffer();
    }

    void make(Image &m, VkFormat format, bool levels) {
        drop(m);
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {uint32_t(width), uint32_t(height), 1};
        m.levels = info.mipLevels = levels ? uint32_t(std::log2(std::max(width, height))) + 1 : 1;
        info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        check(vkCreateImage(device, &info, nullptr, &m.image), "vkCreateImage");
        VkMemoryRequirements need;
        vkGetImageMemoryRequirements(device, m.image, &need);
        m.memory = allocate(need, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
        check(vkBindImageMemory(device, m.image, m.memory, 0), "vkBindImageMemory");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = m.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(device, &view, nullptr, &m.view), "vkCreateImageView");
        view.subresourceRange.levelCount = m.levels;
        check(vkCreateImageView(device, &view, nullptr, &m.all), "vkCreateImageView");
    }
    void drop(Image &m) {
        if (m.view) vkDestroyImageView(device, m.view, nullptr);
        if (m.all) vkDestroyImageView(device, m.all, nullptr);
        if (m.image) vkDestroyImage(device, m.image, nullptr);
        if (m.memory) vkFreeMemory(device, m.memory, nullptr);
        m = Image();
    }

    VkPipeline pipeline(const uint32_t *code, size_t bytes) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = bytes;
        info.pCode = code;
        VkShaderModule module;
        check(vkCreateShaderModule(device, &info, nullptr, &module), "vkCreateShaderModule");
        VkComputePipelineCreateInfo p{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        p.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        p.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        p.stage.module = module;
        p.stage.pName = "main";
        p.layout = layout;
        VkPipeline out = VK_NULL_HANDLE;
        const VkResult r = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &p, nullptr, &out);
        vkDestroyShaderModule(device, module, nullptr);
        check(r, "vkCreateComputePipelines");
        return out;
    }

    void barrier(VkImage image, VkImageLayout from, VkImageLayout to, uint32_t level = 0,
                 uint32_t levels = VK_REMAINING_MIP_LEVELS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, levels, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &b);
    }
    void wait() {
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
                             1, &b, 0, nullptr, 0, nullptr);
    }
    void run(VkPipeline p) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
        vkCmdDispatch(cmd, uint32_t(width + 7) / 8, uint32_t(height + 7) / 8, 1);
        wait();
    }

    void begin() {
        check(vkResetCommandBuffer(cmd, 0), "vkResetCommandBuffer");
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &info), "vkBeginCommandBuffer");
    }
    void submit(VkSemaphore before_, VkSemaphore after) {
        check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        info.waitSemaphoreCount = before_ ? 1 : 0;
        info.pWaitSemaphores = &before_;
        info.pWaitDstStageMask = &stage;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &cmd;
        info.signalSemaphoreCount = after ? 1 : 0;
        info.pSignalSemaphores = &after;
        check(vkResetFences(device, 1, &fence), "vkResetFences");
        check(vkQueueSubmit(queue, 1, &info, fence), "vkQueueSubmit");
        check(vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull), "vkWaitForFences");
    }

    Impl(SDL_Window *w, const std::string &f) : window(w), folder(f) {
        try { create(); } catch (...) { destroy(); throw; }
    }
    ~Impl() { destroy(); }

    void create() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Beyond the Fissure";
        app.apiVersion = VK_API_VERSION_1_3;
        std::vector<const char *> names;
        if (window) {
            unsigned count = 0;
            if (!SDL_Vulkan_GetInstanceExtensions(window, &count, nullptr)) throw std::runtime_error(SDL_GetError());
            names.resize(count);
            SDL_Vulkan_GetInstanceExtensions(window, &count, names.data());
        }
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = uint32_t(names.size());
        info.ppEnabledExtensionNames = names.data();
        check(vkCreateInstance(&info, nullptr, &instance), "vkCreateInstance");
        if (window && !SDL_Vulkan_CreateSurface(window, instance, &surface)) throw std::runtime_error(SDL_GetError());
        chooseDevice();
        createDevice();
        createPipelines();
    }

    void chooseDevice() {
        uint32_t count = 0;
        vkEnumeratePhysicalDevices(instance, &count, nullptr);
        std::vector<VkPhysicalDevice> all(count);
        vkEnumeratePhysicalDevices(instance, &count, all.data());
        int best = -1;
        for (VkPhysicalDevice d : all) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(d, &p);
            if (p.apiVersion < VK_API_VERSION_1_3) continue;
            uint32_t families = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(d, &families, nullptr);
            std::vector<VkQueueFamilyProperties> q(families);
            vkGetPhysicalDeviceQueueFamilyProperties(d, &families, q.data());
            for (uint32_t i = 0; i < families; ++i) {
                const VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;   // graphics: to scale images
                if ((q[i].queueFlags & need) != need) continue;
                VkBool32 shows = VK_TRUE;
                if (surface) vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &shows);
                if (!shows) continue;
                const int score = (Network::missing(d).empty() ? 2 : 0) + (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1 : 0);
                if (score > best) { best = score; physical = d; family = i; properties = p; }
                break;
            }
        }
        if (!physical) throw std::runtime_error("no graphics card with Vulkan 1.3");
        vkGetPhysicalDeviceMemoryProperties(physical, &memory);
        unsupported = Network::missing(physical);
    }

    void createDevice() {
        std::vector<const char *> names;
        if (surface) names.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
        VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &f12};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f11};
        f12.storageBuffer8BitAccess = f12.shaderInt8 = VK_TRUE;
        VkPhysicalDeviceCooperativeMatrixFeaturesKHR matrix{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
        VkPhysicalDeviceShaderFloat8FeaturesEXT float8{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT};
        if (unsupported.empty()) {
            for (const char *name : Network::extensions()) names.push_back(name);
#ifdef BTF_WITH_DLSSNR
            // What the DLSSNR-AMD runtime asks for (its nr_device_features.hpp and nrvk.hpp)
            VkPhysicalDeviceVulkan12Features have12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
            VkPhysicalDeviceFeatures2 have{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &have12};
            vkGetPhysicalDeviceFeatures2(physical, &have);
            features.features.shaderInt16 = have.features.shaderInt16;
            f11.storageBuffer16BitAccess = VK_TRUE;
            f12.shaderFloat16 = f12.vulkanMemoryModel = VK_TRUE;
            f12.vulkanMemoryModelDeviceScope = have12.vulkanMemoryModelDeviceScope;
            f13.subgroupSizeControl = f13.synchronization2 = VK_TRUE;
            matrix.cooperativeMatrix = VK_TRUE;
            float8.shaderFloat8 = float8.shaderFloat8CooperativeMatrix = VK_TRUE;
            f13.pNext = &matrix;
            matrix.pNext = &float8;
#else
            (void)matrix;
            (void)float8;
#endif
        }
        const float priority = 1;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = family;
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &features};
        info.queueCreateInfoCount = 1;
        info.pQueueCreateInfos = &q;
        info.enabledExtensionCount = uint32_t(names.size());
        info.ppEnabledExtensionNames = names.data();
        check(vkCreateDevice(physical, &info, nullptr, &device), "vkCreateDevice");
        vkGetDeviceQueue(device, family, 0, &queue);

        VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        p.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        p.queueFamilyIndex = family;
        check(vkCreateCommandPool(device, &p, nullptr, &pool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo c{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        c.commandPool = pool;
        c.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        c.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device, &c, &cmd), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        check(vkCreateFence(device, &fi, nullptr, &fence), "vkCreateFence");
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(device, &si, nullptr, &acquired), "vkCreateSemaphore");
    }

    void createPipelines() {
        VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        s.magFilter = s.minFilter = VK_FILTER_LINEAR;
        s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        s.maxLod = VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(device, &s, nullptr, &sampler), "vkCreateSampler");

        const VkDescriptorType B = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, T = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                               I = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        const VkDescriptorType types[] = {B, B, T, I, I, I, I, B, B, B, B, B};
        VkDescriptorSetLayoutBinding bindings[12]{};
        for (uint32_t i = 0; i < 12; ++i) bindings[i] = {i, types[i], 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo l{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        l.bindingCount = 12;
        l.pBindings = bindings;
        check(vkCreateDescriptorSetLayout(device, &l, nullptr, &setLayout), "vkCreateDescriptorSetLayout");
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        check(vkCreatePipelineLayout(device, &pl, nullptr, &layout), "vkCreatePipelineLayout");
        const VkDescriptorPoolSize sizes[] = {{B, 7}, {T, 1}, {I, 4}};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = 1;
        dp.poolSizeCount = 3;
        dp.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &dp, nullptr, &descriptors), "vkCreateDescriptorPool");
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        a.descriptorPool = descriptors;
        a.descriptorSetCount = 1;
        a.pSetLayouts = &setLayout;
        check(vkAllocateDescriptorSets(device, &a, &set), "vkAllocateDescriptorSets");

        flat = pipeline(FLAT_SPV, sizeof FLAT_SPV);
        material = pipeline(MATERIAL_SPV, sizeof MATERIAL_SPV);
        compose = pipeline(COMPOSE_SPV, sizeof COMPOSE_SPV);
        make(params, sizeof(Params));
        memset(params.data, 0, sizeof(Params));
        make(photoPixels, 16);
        make(owners, 16);
        make(places, sizeof(Place) * 65536);
        make(files, sizeof(File));
        make(paint, 16);
        bindBuffers();
    }

    void bindBuffers() {
        const Buffer *all[5] = {&photoPixels, &owners, &places, &files, &paint};
        for (uint32_t i = 0; i < 5; ++i) {
            const VkDescriptorBufferInfo b{all[i]->buffer, 0, VK_WHOLE_SIZE};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = set;
            w.dstBinding = 7 + i;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.pBufferInfo = &b;
            vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
        }
    }

    void destroy() {
        if (device) {
            vkDeviceWaitIdle(device);
            network.reset();
            dropSwapchain();
            for (Image *m : {&flatImage, &frame, &before, &result}) drop(*m);
            drop(params);
            drop(pixels);
            for (Buffer *b : {&photoPixels, &owners, &places, &files, &paint}) drop(*b);
            for (VkPipeline p : {flat, material, compose}) vkDestroyPipeline(device, p, nullptr);
            vkDestroyDescriptorPool(device, descriptors, nullptr);
            vkDestroyPipelineLayout(device, layout, nullptr);
            vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
            vkDestroySampler(device, sampler, nullptr);
            vkDestroySemaphore(device, acquired, nullptr);
            vkDestroyFence(device, fence, nullptr);
            vkDestroyCommandPool(device, pool, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }

    // ---- the screen

    void dropSwapchain() {
        for (VkSemaphore s : drawn) vkDestroySemaphore(device, s, nullptr);
        drawn.clear();
        screens.clear();
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }

    // False while there is nothing to show it on (a minimised window)
    bool makeSwapchain() {
        vkDeviceWaitIdle(device);
        dropSwapchain();
        VkSurfaceCapabilitiesKHR caps;
        check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        screen = caps.currentExtent;
        if (screen.width == UINT32_MAX) {
            int w = 0, h = 0;
            SDL_Vulkan_GetDrawableSize(window, &w, &h);
            screen.width = std::min(std::max(uint32_t(w), caps.minImageExtent.width), caps.maxImageExtent.width);
            screen.height = std::min(std::max(uint32_t(h), caps.minImageExtent.height), caps.maxImageExtent.height);
        }
        if (!screen.width || !screen.height) return false;
        uint32_t count = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(count);
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats.data());
        if (formats.empty()) throw std::runtime_error("the screen has no picture format");
        VkSurfaceFormatKHR format = formats[0];
        for (const auto &f : formats)
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { format = f; break; }
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface;
        info.minImageCount = caps.maxImageCount ? std::min(caps.minImageCount + 1, caps.maxImageCount) : caps.minImageCount + 1;
        info.imageFormat = format.format;
        info.imageColorSpace = format.colorSpace;
        info.imageExtent = screen;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
            ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        info.clipped = VK_TRUE;
        check(vkCreateSwapchainKHR(device, &info, nullptr, &swapchain), "vkCreateSwapchainKHR");
        vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr);
        screens.resize(count);
        vkGetSwapchainImagesKHR(device, swapchain, &count, screens.data());
        for (uint32_t i = 0; i < count; ++i) {
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VkSemaphore s;
            check(vkCreateSemaphore(device, &si, nullptr, &s), "vkCreateSemaphore");
            drawn.push_back(s);
        }
        return true;
    }

    void present() {
        if (!surface || !hasPicture) return;
        int w = 0, h = 0;
        SDL_Vulkan_GetDrawableSize(window, &w, &h);
        if (!w || !h || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) return;
        if ((!swapchain || uint32_t(w) != screen.width || uint32_t(h) != screen.height) && !makeSwapchain()) return;
        uint32_t index = 0;
        VkResult r = vkAcquireNextImageKHR(device, swapchain, 1000000000ull, acquired, VK_NULL_HANDLE, &index);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) {
            if (!makeSwapchain()) return;
            r = vkAcquireNextImageKHR(device, swapchain, 1000000000ull, acquired, VK_NULL_HANDLE, &index);
        }
        if (r == VK_TIMEOUT || r == VK_NOT_READY || r == VK_ERROR_OUT_OF_DATE_KHR) return;
        check(r, "vkAcquireNextImageKHR");

        begin();
        barrier(screens[index], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const VkClearColorValue black{};
        const VkImageSubresourceRange whole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, screens[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &whole);
        wait();
        const int sw = int(screen.width), sh = int(screen.height);
        const int pw = std::min(sw, sh * width / height), ph = std::min(sh, sw * height / width);
        const int x = (sw - pw) / 2, y = (sh - ph) / 2;
        VkImageBlit b{};
        b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.srcOffsets[1] = {width, height, 1};
        b.dstOffsets[0] = {x, y, 0};
        b.dstOffsets[1] = {x + pw, y + ph, 1};
        vkCmdBlitImage(cmd, result.image, VK_IMAGE_LAYOUT_GENERAL, screens[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &b, VK_FILTER_LINEAR);
        barrier(screens[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        submit(acquired, drawn[index]);
        VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        p.waitSemaphoreCount = 1;
        p.pWaitSemaphores = &drawn[index];
        p.swapchainCount = 1;
        p.pSwapchains = &swapchain;
        p.pImageIndices = &index;
        r = vkQueuePresentKHR(queue, &p);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) makeSwapchain();
        else check(r, "vkQueuePresentKHR");
    }

    // ---- the picture

    bool mustLoad(const Settings &s) const {
        return s.neural > 0 && unsupported.empty() &&
               (networkModel != int(s.model) || networkWidth != s.columns() || networkHeight != s.rows());
    }

    void setUp(const Settings &s) {
        const VkDeviceSize bytes = VkDeviceSize(s.columns()) * s.rows() * int(s.smooth) * int(s.smooth);
        const bool resized = width != s.columns() || height != s.rows();
        if (resized || pixels.size != (bytes + 3) / 4 * 4) {
            vkDeviceWaitIdle(device);
            if (resized) {
                network.reset();
                networkModel = -1;
                width = s.columns();
                height = s.rows();
                hasPicture = false;
                make(flatImage, VK_FORMAT_R16G16B16A16_SFLOAT, true);
                make(frame, VK_FORMAT_R16G16B16A16_SFLOAT, false);
                make(before, VK_FORMAT_R16G16B16A16_SFLOAT, false);
                make(result, VK_FORMAT_R8G8B8A8_UNORM, false);
            }
            make(pixels, (bytes + 3) / 4 * 4);
            pixelsThere.clear();
            const VkDescriptorBufferInfo b[2] = {{params.buffer, 0, VK_WHOLE_SIZE}, {pixels.buffer, 0, VK_WHOLE_SIZE}};
            const VkDescriptorImageInfo m[5] = {
                {sampler, flatImage.all, VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, flatImage.view, VK_IMAGE_LAYOUT_GENERAL},
                {VK_NULL_HANDLE, frame.view, VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, before.view, VK_IMAGE_LAYOUT_GENERAL},
                {VK_NULL_HANDLE, result.view, VK_IMAGE_LAYOUT_GENERAL}};
            VkWriteDescriptorSet w[7]{};
            for (uint32_t i = 0; i < 7; ++i) {
                w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w[i].dstSet = set;
                w[i].dstBinding = i;
                w[i].descriptorCount = 1;
                w[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                    : i == 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                if (i < 2) w[i].pBufferInfo = &b[i]; else w[i].pImageInfo = &m[i - 2];
            }
            vkUpdateDescriptorSets(device, 7, w, 0, nullptr);
        }
        if (mustLoad(s)) {
            vkDeviceWaitIdle(device);
            network.reset();
            networkWidth = width;
            networkHeight = height;
            networkModel = int(s.model);
            failure.clear();
            note.clear();
            try {
                network.reset(new Network({instance, physical, device, queue, family}, folder, width, height, s.model > 0));
                note = network->note();
            } catch (const std::exception &e) {
                failure = e.what();
            }
            if (!failure.empty() || !note.empty())
                fprintf(stderr, "[WARN] DLSS 5: %s\n", (failure.empty() ? note : failure).c_str());
        }
    }

    // To the card, but only the rows that are not there yet: most of a picture is as it was
    static void copyRows(const Buffer &to, std::vector<uint8_t> &there, const void *from, size_t row, int rows) {
        const bool all = there.size() != row * size_t(rows);
        if (all) there.resize(row * size_t(rows));
        Workers::all().run(rows, 16, [&](int first, int end) {
            for (int y = first; y < end; ++y) {
                const size_t at = size_t(y) * row;
                const char *line = static_cast<const char *>(from) + at;
                if (!all && !memcmp(&there[at], line, row)) continue;
                memcpy(static_cast<char *>(to.data) + at, line, row);
                memcpy(&there[at], line, row);
            }
        });
    }

    // The painted figures that are seen, copied to the card when they are first needed, with what the colours of now make of them
    void useSprites(const Settings &s, Sprites &sprites, const uint16_t *from, const std::vector<uint16_t> &numbers, const float (*palette)[4]) {
        const size_t count = size_t(width) * height * int(s.smooth) * int(s.smooth);
        const std::vector<SpriteFile> &all = sprites.files();
        if (paintAt.size() != all.size()) {
            vkDeviceWaitIdle(device);
            paintAt.assign(all.size(), -1);
            painted = 0;
            make(files, sizeof(File) * std::max<size_t>(all.size(), 1));
            memset(files.data, 0, size_t(files.size));
            make(paint, PAINT);
            bindBuffers();
            // All that there is room for, now: one that is read when it is first seen makes the game stumble
            std::vector<int> fresh;
            for (size_t i = 0; i < all.size(); ++i)
                if (all[i].there) { if (!use(int(i), all[i], palette, false)) break; fresh.push_back(int(i)); }
            Workers::all().run(int(fresh.size()), 4, [&](int first, int end) {
                for (int i = first; i < end; ++i) {
                    const size_t n = size_t(fresh[size_t(i)]);
                    copyPaint(all[n], static_cast<uint32_t *>(paint.data) + paintAt[n], static_cast<const File *>(files.data)[n].levels);
                }
            });
        }
        if (owners.size < count * 2) {
            vkDeviceWaitIdle(device);
            make(owners, (count * 2 + 3) / 4 * 4);
            ownersThere.clear();
            bindBuffers();
        }
        copyRows(owners, ownersThere, from, size_t(width) * int(s.smooth) * 2, height * int(s.smooth));
        const std::vector<Drawn> &drawn = sprites.drawn();
        Place *place = static_cast<Place *>(places.data);
        for (uint16_t n : sprites.news()) {
            const Drawn &d = drawn[n];
            place[n] = {{d.left, d.top}, {d.across, d.down}, std::max(d.file, 0), {}};
        }
        std::vector<bool> seen(all.size(), false);
        for (uint16_t n : numbers) if (drawn[n].file >= 0) seen[size_t(drawn[n].file)] = true;
        for (int again = 0; again < 2; ++again) {
            bool fits = true;
            for (size_t i = 0; i < all.size() && fits; ++i) if (seen[i]) fits = use(int(i), all[i], palette);
            if (fits) break;
            std::fill(paintAt.begin(), paintAt.end(), -1);       // full: only those of this picture
            painted = 0;
        }
    }

    // A figure and its smaller copies
    static void copyPaint(const SpriteFile &f, uint32_t *to, int levels) {
        memcpy(to, f.colours.data(), f.colours.size() * 4);
        to += f.colours.size();
        std::vector<uint32_t> large = f.colours, small;
        for (int l = 1, w = f.width, h = f.height; l < levels; ++l) {
            const int sw = w / 2, sh = h / 2;
            small.resize(size_t(sw) * sh);
            for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x) {
                const uint32_t a = large[size_t(y) * 2 * w + x * 2], b = large[size_t(y) * 2 * w + x * 2 + 1];
                const uint32_t c = large[size_t(y * 2 + 1) * w + x * 2], d = large[size_t(y * 2 + 1) * w + x * 2 + 1];
                uint32_t v = 0;
                for (int k = 0; k < 32; k += 8) v |= ((a >> k & 255) + (b >> k & 255) + (c >> k & 255) + (d >> k & 255) + 2) / 4 << k;
                small[size_t(y) * sw + x] = v;
            }
            memcpy(to, small.data(), small.size() * 4);
            to += small.size();
            large = small;
            w = sw;
            h = sh;
        }
    }

    // now: false when it is copied later (copyPaint)
    bool use(int n, const SpriteFile &f, const float (*palette)[4], bool now = true) {
        File &out = static_cast<File *>(files.data)[n];
        out.kind = f.kind;
        if (f.kind == LIGHT) return true;
        if (paintAt[size_t(n)] < 0) {
            int levels = 1;
            size_t need = size_t(f.width) * f.height;
            for (int w = f.width, h = f.height; levels < 5 && w > 8 && h > 8; ++levels) { w /= 2; h /= 2; need += size_t(w) * h; }
            if ((painted + need) * 4 > PAINT) return false;
            if (now) copyPaint(f, static_cast<uint32_t *>(paint.data) + painted, levels);
            paintAt[size_t(n)] = int(painted);
            painted += need;
            out.levels = levels;
        }
        out.start = paintAt[size_t(n)];
        out.width = f.width;
        out.height = f.height;
        float was[16][4], low = 1, high = 0, lowWas = 1, highWas = 0;
        linear(f.palette, was);
        const auto grey = [](const float *c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; };
        for (int i = 0; i < 16; ++i) {
            if (f.share[i] < 0.01f) continue;
            low = std::min(low, grey(palette[i]));
            high = std::max(high, grey(palette[i]));
            lowWas = std::min(lowWas, grey(was[i]));
            highWas = std::max(highWas, grey(was[i]));
        }
        change(was, palette, f.share, out.change, true);
        // White all over in a flash: then it is its outline that is seen
        const float flash = (high - low) / std::max(highWas - lowWas, 0.001f);
        out.shown = high > 0.3f && highWas - lowWas > 0.01f ? std::clamp(flash * 8, 0.f, 1.f) : 1.f;
        return true;
    }

    void draw(const Settings &s, const uint8_t *from, const uint32_t *palette, const uint8_t *text,
              const std::vector<PhotoLayer> &photos, float seconds, Sprites *sprites, const uint16_t *owners_, const std::vector<uint16_t> *numbers) {
        setUp(s);
        copyRows(pixels, pixelsThere, from, size_t(width) * int(s.smooth), height * int(s.smooth));
        Params &p = *static_cast<Params *>(params.data);
        linear(palette, p.palette);
        p.figures = sprites && owners_ && numbers && s.figures > 0;
        p.glow = s.glow;
        p.keep = s.keep;
        if (p.figures) useSprites(s, *sprites, owners_, *numbers, p.palette);
        p.layers = 0;
        p.time = seconds;
        p.motion = s.motion;
        const size_t count = s.photo ? std::min<size_t>(photos.size(), 2) : 0;
        size_t most = slotPixels;
        for (size_t i = 0; i < count; ++i) most = std::max(most, photos[i].photo->pixels.size());
        if (most > slotPixels) {
            make(photoPixels, most * 2 * 4);
            bindBuffers();
            slotPixels = most;
            inSlot[0] = inSlot[1] = nullptr;
        }
        for (size_t i = 0; i < count; ++i) {
            const PhotoLayer &from = photos[i];
            const Photo *photo = from.photo, *other = count > 1 ? photos[1 - i].photo : nullptr;
            int slot = inSlot[0] == photo ? 0 : inSlot[1] == photo ? 1 : -1;
            if (slot < 0) {
                slot = inSlot[0] && inSlot[0] == other ? 1 : 0;      // not the one that is still wanted
                memcpy(static_cast<uint32_t *>(photoPixels.data) + slot * slotPixels, photo->pixels.data(), photo->pixels.size() * 4);
                memcpy(p.room[slot], photo->page.data(), sizeof p.room[slot]);
                inSlot[slot] = photo;
                std::fill(slotShare[slot], slotShare[slot] + 16, 0.f);
                for (uint8_t c : photo->page) slotShare[slot][c & 15] += 1.f / float(photo->page.size());
            }
            Params::Layer &l = p.layer[p.layers++];
            l.photoSize[0] = photo->width;
            l.photoSize[1] = photo->height;
            l.start = int32_t(slot * slotPixels);
            l.slot = slot;
            l.exact = from.exact;
            l.dy = from.dy;
            l.top = from.top;
            l.bottom = from.bottom;
            linear(photo->palette, l.palette);
            change(l.palette, p.palette, slotShare[slot], l.change, false);
            // In a flash or at the end of a fade all colours become one, and then there is nothing to be seen
            const auto spread = [&](const float (*c)[4]) {
                float low = 1, high = 0;
                for (int used = 0; used < 16; ++used) {
                    if (slotShare[slot][used] == 0) continue;
                    const float y = 0.2126f * c[used][0] + 0.7152f * c[used][1] + 0.0722f * c[used][2];
                    low = std::min(low, y);
                    high = std::max(high, y);
                }
                return high - low;
            };
            l.palette[0][3] = std::clamp(spread(p.palette) / std::max(spread(l.palette), 0.001f) * 8.f, 0.f, 1.f);
        }
        p.size[0] = width;
        p.size[1] = height;
        p.smoothing = int(s.smooth);
        p.strength = s.strength;
        p.texture = s.texture;
        p.relief = s.relief;
        p.light = s.light;
        p.grain = s.grain;
        p.compare = s.compare;
        p.seed += 2;
        p.osd = text != nullptr;
        if (text) memcpy(p.text, text, sizeof p.text);

        begin();
        const auto fresh = VK_IMAGE_LAYOUT_UNDEFINED, general = VK_IMAGE_LAYOUT_GENERAL;
        for (Image *m : {&flatImage, &frame, &before, &result}) barrier(m->image, fresh, general);
        run(flat);
        for (uint32_t i = 1; i < flatImage.levels; ++i) {
            VkImageBlit b{};
            b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1};
            b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
            b.srcOffsets[1] = {std::max(width >> (i - 1), 1), std::max(height >> (i - 1), 1), 1};
            b.dstOffsets[1] = {std::max(width >> i, 1), std::max(height >> i, 1), 1};
            vkCmdBlitImage(cmd, flatImage.image, general, flatImage.image, general, 1, &b, VK_FILTER_LINEAR);
            wait();
        }
        run(material);
        ran = s.neural > 0 && network && network->record(cmd, frame.image, s);
        p.neural = ran;
        wait();
        run(compose);
        submit(VK_NULL_HANDLE, VK_NULL_HANDLE);
        hasPicture = true;
    }

    std::vector<uint8_t> picture() {
        const size_t bytes = size_t(width) * height * 4;
        Buffer out;
        make(out, bytes, true);
        begin();
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {uint32_t(width), uint32_t(height), 1};
        vkCmdCopyImageToBuffer(cmd, result.image, VK_IMAGE_LAYOUT_GENERAL, out.buffer, 1, &c);
        wait();
        submit(VK_NULL_HANDLE, VK_NULL_HANDLE);
        const uint8_t *data = static_cast<const uint8_t *>(out.data);
        std::vector<uint8_t> rgba(data, data + bytes);
        drop(out);
        return rgba;
    }
};

Renderer::Renderer(SDL_Window *window, const std::string &folder) : _impl(new Impl(window, folder)) {}
Renderer::~Renderer() {}
void Renderer::draw(const Settings &s, const uint8_t *pixels, const uint32_t *palette, const uint8_t *text,
                    const std::vector<PhotoLayer> &photos, float seconds, Sprites *sprites, const uint16_t *owners, const std::vector<uint16_t> *numbers) {
    _impl->draw(s, pixels, palette, text, photos, seconds, sprites, owners, numbers);
}
void Renderer::present() { _impl->present(); }
std::vector<uint8_t> Renderer::picture(int *width, int *height) {
    *width = _impl->width;
    *height = _impl->height;
    return _impl->picture();
}
bool Renderer::mustLoad(const Settings &s) const { return _impl->mustLoad(s); }
bool Renderer::networkRan() const { return _impl->ran; }
float Renderer::networkMilliseconds() const { return _impl->ran ? _impl->network->milliseconds() : 0; }
std::string Renderer::gpu() const { return _impl->properties.deviceName; }
std::string Renderer::networkState() const {
    if (!_impl->unsupported.empty()) return _impl->unsupported;
    if (!_impl->failure.empty()) return _impl->failure;
    if (!_impl->note.empty()) return _impl->note;
    return _impl->ran ? "running" : "off";
}
