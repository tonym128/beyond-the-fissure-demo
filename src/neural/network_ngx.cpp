// Native NVIDIA NGX Vulkan backend for DLSS 5 Neural Rendering (Feature 18 / nvngx_dlssnr).
// Compiled when BTF_WITH_NGX is defined against the official NVIDIA NGX SDK headers (nvsdk_ngx_vk.h).
// Loads nvngx_dlssnr.dll on Windows or libnvidia-ngx.so on Linux directly on supported NVIDIA GPUs.
#ifdef BTF_WITH_NGX

#include "neural/network.h"

#include <nvsdk_ngx_vk.h>
#include <nvsdk_ngx_helpers_vk.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

constexpr unsigned int kNgxFeatureNeuralRendering = 18; // DLSSNR / nvngx_dlssnr
constexpr unsigned int kNvidiaVendorId = 0x10DE;

void checkVk(VkResult r, const char *what) {
    if (r != VK_SUCCESS)
        throw std::runtime_error(std::string(what) + " failed (VkResult " + std::to_string(int(r)) + ")");
}

void checkNgx(NVSDK_NGX_Result r, const char *what) {
    if (NVSDK_NGX_FAILED(r))
        throw std::runtime_error(std::string(what) + " failed (NVSDK_NGX_Result 0x" +
                                 [] (unsigned int v) {
                                     char buf[16];
                                     snprintf(buf, sizeof buf, "%08X", v);
                                     return std::string(buf);
                                 }(static_cast<unsigned int>(r)) + ")");
}

std::string findNgxRuntimePath(const std::string &folder) {
    std::error_code ec;
    const std::filesystem::path base(folder);
#ifdef _WIN32
    for (const auto &candidate : {base / "nvngx_dlssnr.dll", base / "dlssnr" / "nvngx_dlssnr.dll"}) {
        if (std::filesystem::is_regular_file(candidate, ec)) return candidate.string();
    }
    return {};
#else
    for (const auto &candidate : {base / "libnvidia-ngx.so", base / "libnvidia-ngx.so.1"}) {
        if (std::filesystem::is_regular_file(candidate, ec)) return candidate.string();
    }
    return {};
#endif
}

struct ImageAlloc {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0;

    void create(VkDevice device, VkPhysicalDevice physical, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage) {
        width = w; height = h; format = fmt;
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = fmt;
        info.extent = {w, h, 1};
        info.mipLevels = 1;
        info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        checkVk(vkCreateImage(device, &info, nullptr, &image), "vkCreateImage (NGX)");

        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, image, &req);
        VkPhysicalDeviceMemoryProperties memProps{};
        vkGetPhysicalDeviceMemoryProperties(physical, &memProps);
        uint32_t typeIndex = UINT32_MAX;
        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
            if ((req.memoryTypeBits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
                typeIndex = i;
                break;
            }
        }
        if (typeIndex == UINT32_MAX) throw std::runtime_error("NGX: no device-local memory type for image");

        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = typeIndex;
        checkVk(vkAllocateMemory(device, &alloc, nullptr, &memory), "vkAllocateMemory (NGX)");
        checkVk(vkBindImageMemory(device, image, memory, 0), "vkBindImageMemory (NGX)");

        VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = fmt;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        checkVk(vkCreateImageView(device, &viewInfo, nullptr, &view), "vkCreateImageView (NGX)");
    }

    void destroy(VkDevice device) {
        if (view) vkDestroyImageView(device, view, nullptr);
        if (image) vkDestroyImage(device, image, nullptr);
        if (memory) vkFreeMemory(device, memory, nullptr);
        view = VK_NULL_HANDLE;
        image = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
    }
};

void barrierImage(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                  VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                  VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.oldLayout = oldLayout;
    b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

NVSDK_NGX_Resource_VK makeNgxImageResource(const ImageAlloc &img, bool readWrite) {
    NVSDK_NGX_Resource_VK res{};
    res.Type = NVSDK_NGX_RESOURCE_VK_TYPE_VK_IMAGEVIEW;
    res.ReadWrite = readWrite;
    res.Resource.ImageViewInfo.ImageView = img.view;
    res.Resource.ImageViewInfo.Image = img.image;
    res.Resource.ImageViewInfo.SubresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    res.Resource.ImageViewInfo.Format = img.format;
    res.Resource.ImageViewInfo.Width = img.width;
    res.Resource.ImageViewInfo.Height = img.height;
    return res;
}

} // namespace

struct Network::Impl {
    Device dev{};
    uint32_t width = 0, height = 0;
    bool initialized = false;
    bool proxiesCleared = false;
    bool needsReset = true;
    float avgMs = 0.0f;
    std::string noteText;

    NVSDK_NGX_Parameter *params = nullptr;
    NVSDK_NGX_Handle *feature = nullptr;

    ImageAlloc colorIn;
    ImageAlloc colorOut;
    ImageAlloc mvecZero;
    ImageAlloc depthZero;

#ifdef _WIN32
    HMODULE dlssnrLib = nullptr;
#else
    void *ngxLib = nullptr;
#endif

    void cleanup() {
        if (feature) {
            NVSDK_NGX_VULKAN_ReleaseFeature(feature);
            feature = nullptr;
        }
        if (params) {
            NVSDK_NGX_VULKAN_DestroyParameters(params);
            params = nullptr;
        }
        colorIn.destroy(dev.device);
        colorOut.destroy(dev.device);
        mvecZero.destroy(dev.device);
        depthZero.destroy(dev.device);
        if (initialized) {
            NVSDK_NGX_VULKAN_Shutdown1(dev.device);
            initialized = false;
        }
#ifdef _WIN32
        if (dlssnrLib) { FreeLibrary(dlssnrLib); dlssnrLib = nullptr; }
#else
        if (ngxLib) { dlclose(ngxLib); ngxLib = nullptr; }
#endif
    }
};

std::vector<const char *> Network::extensions() {
    // Callers with the NGX SDK can query NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements
    // once an instance/physical device are created; no RDNA4 cooperative-matrix/float8 required here.
    return {};
}

std::string Network::missing(VkPhysicalDevice physical) {
    if (!physical) return "no Vulkan physical device";
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical, &props);
    if (props.vendorID != kNvidiaVendorId) {
        return std::string("NVIDIA NGX requires an NVIDIA GPU (found ") + props.deviceName + ")";
    }
    return "";
}

Network::Network(const Device &d, const std::string &folder, int width, int height, bool full)
    : _impl(new Impl) {
    _impl->dev = d;
    _impl->width = uint32_t(width);
    _impl->height = uint32_t(height);

    const std::string gpuMissing = missing(d.physical);
    if (!gpuMissing.empty()) throw std::runtime_error(gpuMissing);

    const std::string localRuntime = findNgxRuntimePath(folder);
#ifdef _WIN32
    const std::filesystem::path dataPath = localRuntime.empty()
        ? std::filesystem::path(folder)
        : std::filesystem::path(localRuntime).parent_path();
    if (!localRuntime.empty()) {
        std::wstring wide = std::filesystem::path(localRuntime).wstring();
        _impl->dlssnrLib = LoadLibraryW(wide.c_str());
        if (!_impl->dlssnrLib) {
            throw std::runtime_error("cannot load " + localRuntime + " (Win32 error " + std::to_string(GetLastError()) + ")");
        }
    }
    const std::wstring wideData = dataPath.wstring();
    NVSDK_NGX_FeatureCommonInfo common{};
    const wchar_t *searchPaths[] = {wideData.c_str()};
    common.PathListInfo.Path = searchPaths;
    common.PathListInfo.Length = 1;
    NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_Init_with_ProjectID(
        "beyond-the-fissure", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0.0",
        wideData.c_str(), d.instance, d.physical, d.device,
        vkGetInstanceProcAddr, vkGetDeviceProcAddr, &common, NVSDK_NGX_Version_API);
#else
    if (!localRuntime.empty()) {
        _impl->ngxLib = dlopen(localRuntime.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!_impl->ngxLib) {
            throw std::runtime_error("cannot load " + localRuntime + ": " + dlerror());
        }
    } else {
        _impl->ngxLib = dlopen("libnvidia-ngx.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!_impl->ngxLib) {
            throw std::runtime_error("libnvidia-ngx.so.1 not found (install NVIDIA Vulkan driver or place it in " + folder + ")");
        }
    }
    const std::filesystem::path dataPath(folder);
    const std::wstring wideData = dataPath.wstring();
    NVSDK_NGX_FeatureCommonInfo common{};
    const wchar_t *searchPaths[] = {wideData.c_str()};
    common.PathListInfo.Path = searchPaths;
    common.PathListInfo.Length = 1;
    NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_Init_with_ProjectID(
        "beyond-the-fissure", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0.0",
        wideData.c_str(), d.instance, d.physical, d.device,
        vkGetInstanceProcAddr, vkGetDeviceProcAddr, &common, NVSDK_NGX_Version_API);
#endif
    try {
        checkNgx(r, "NVSDK_NGX_VULKAN_Init_with_ProjectID");
        _impl->initialized = true;

        checkNgx(NVSDK_NGX_VULKAN_GetCapabilityParameters(&_impl->params), "NVSDK_NGX_VULKAN_GetCapabilityParameters");

        _impl->colorIn.create(d.device, d.physical, _impl->width, _impl->height, VK_FORMAT_R16G16B16A16_SFLOAT,
                              VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        _impl->colorOut.create(d.device, d.physical, _impl->width, _impl->height, VK_FORMAT_R16G16B16A16_SFLOAT,
                               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        _impl->mvecZero.create(d.device, d.physical, _impl->width, _impl->height, VK_FORMAT_R16G16_SFLOAT,
                               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        _impl->depthZero.create(d.device, d.physical, _impl->width, _impl->height, VK_FORMAT_R32_SFLOAT,
                                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);

        _impl->params->Set("DLSSNR.Scale", 1.0f);
        _impl->params->Set("DLSSNR.ScalingRatio", 1.0f);
        _impl->params->Set("DLSSNR.Hint.Render.Preset", full ? 1 : 0);
        _impl->params->Set("DLSSNR.DepthInverted", 0);
        _impl->params->Set("Width", _impl->width);
        _impl->params->Set("Height", _impl->height);

        // Create Feature 18 (DLSS Neural Rendering) on a one-shot command buffer.
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.queueFamilyIndex = d.family;
        checkVk(vkCreateCommandPool(d.device, &poolInfo, nullptr, &pool), "vkCreateCommandPool (NGX init)");

        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkCommandBufferAllocateInfo cmdInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cmdInfo.commandPool = pool;
        cmdInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmdInfo.commandBufferCount = 1;
        checkVk(vkAllocateCommandBuffers(d.device, &cmdInfo, &cmd), "vkAllocateCommandBuffers (NGX init)");

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        checkVk(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer (NGX init)");

        checkNgx(NVSDK_NGX_VULKAN_CreateFeature(cmd, static_cast<NVSDK_NGX_Feature>(kNgxFeatureNeuralRendering),
                                                _impl->params, &_impl->feature),
                 "NVSDK_NGX_VULKAN_CreateFeature (DLSSNR)");

        checkVk(vkEndCommandBuffer(cmd), "vkEndCommandBuffer (NGX init)");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        checkVk(vkQueueSubmit(d.queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit (NGX init)");
        checkVk(vkQueueWaitIdle(d.queue), "vkQueueWaitIdle (NGX init)");
        vkDestroyCommandPool(d.device, pool, nullptr);

        _impl->noteText = localRuntime.empty()
            ? "NVIDIA NGX (system runtime)"
            : ("NVIDIA NGX (" + localRuntime + ")");
    } catch (...) {
        _impl->cleanup();
        throw;
    }
}

Network::~Network() {
    if (_impl) _impl->cleanup();
}

bool Network::record(VkCommandBuffer cmd, VkImage image, const Settings &s) {
    if (!_impl || !_impl->feature || !_impl->params) return false;

    const auto start = std::chrono::steady_clock::now();

    if (!_impl->proxiesCleared) {
        barrierImage(cmd, _impl->colorIn.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                     0, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        barrierImage(cmd, _impl->mvecZero.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        barrierImage(cmd, _impl->depthZero.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        barrierImage(cmd, _impl->colorOut.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                     0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        const VkClearColorValue zero{};
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, _impl->mvecZero.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
        vkCmdClearColorImage(cmd, _impl->depthZero.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);

        barrierImage(cmd, _impl->mvecZero.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        barrierImage(cmd, _impl->depthZero.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        _impl->proxiesCleared = true;
    }

    NVSDK_NGX_Resource_VK colorInRes = makeNgxImageResource(_impl->colorIn, false);
    NVSDK_NGX_Resource_VK colorOutRes = makeNgxImageResource(_impl->colorOut, true);
    NVSDK_NGX_Resource_VK mvecRes = makeNgxImageResource(_impl->mvecZero, false);
    NVSDK_NGX_Resource_VK depthRes = makeNgxImageResource(_impl->depthZero, false);

    _impl->params->Set("DLSSNR.Color", &colorInRes);
    _impl->params->Set("DLSSNR.Output", &colorOutRes);
    _impl->params->Set("DLSSNR.MVec", &mvecRes);
    _impl->params->Set("DLSSNR.Depth", &depthRes);
    _impl->params->Set("DLSSNR.MVecScale", 1.0f);
    _impl->params->Set("DLSSNR.DepthInverted", 0);
    _impl->params->Set("DLSSNR.Reset", _impl->needsReset ? 1 : 0);
    _impl->params->Set("DLSSNR.Intensity", s.intensity);
    _impl->params->Set("DLSSNR.LocalTone", s.tone);
    _impl->params->Set("DLSSNR.LocalStructure", s.structure);
    _impl->params->Set("DLSSNR.Style", int(s.style));

    const int passes = std::max(1, int(s.passes));
    for (int pass = 0; pass < passes; ++pass) {
        if (pass) _impl->params->Set("DLSSNR.LocalTone", 0.0f);
        _impl->params->Set("DLSSNR.Style", pass + 1 == passes ? int(s.style) : 0);

        // Copy caller's RGBA16F image into colorIn so NGX always gets a valid VkImageView.
        barrierImage(cmd, image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        barrierImage(cmd, _impl->colorIn.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkImageCopy region{};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.extent = {_impl->width, _impl->height, 1};
        vkCmdCopyImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       _impl->colorIn.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        barrierImage(cmd, _impl->colorIn.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        barrierImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_EvaluateFeature(cmd, _impl->feature, _impl->params, nullptr);
        if (NVSDK_NGX_FAILED(r)) return false;

        // Copy DLSSNR output back into caller's RGBA16F image in GENERAL layout.
        barrierImage(cmd, _impl->colorOut.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        barrierImage(cmd, image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        vkCmdCopyImage(cmd, _impl->colorOut.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        barrierImage(cmd, _impl->colorOut.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        barrierImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    _impl->needsReset = false;

    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    _impl->avgMs = _impl->avgMs == 0.0f ? ms : (_impl->avgMs * 0.9f + ms * 0.1f);
    return true;
}

float Network::milliseconds() const { return _impl ? _impl->avgMs : 0.0f; }
std::string Network::note() const { return _impl ? _impl->noteText : std::string(); }

#endif // BTF_WITH_NGX
