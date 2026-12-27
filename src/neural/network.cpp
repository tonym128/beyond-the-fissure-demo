#include "neural/network.h"

#include <stdexcept>
#include <string.h>

#ifdef BTF_WITH_DLSSNR
#include "nr_runtime.hpp"
#include <filesystem>

struct Network::Impl {
    std::unique_ptr<nr::Runtime> runtime;
    uint32_t width, height;
};

std::vector<const char *> Network::extensions() {
    return {VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME, VK_EXT_SHADER_FLOAT8_EXTENSION_NAME};
}

std::string Network::missing(VkPhysicalDevice physical) {
    uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> have(count);
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, have.data());
    for (const char *want : extensions()) {
        bool found = false;
        for (const auto &e : have) found |= !strcmp(e.extensionName, want);
        if (!found) return std::string("this graphics card or driver has no ") + want + " (it takes an RDNA4 card and Mesa 26.2)";
    }
    return "";
}

Network::Network(const Device &d, const std::string &folder, int width, int height, bool full) : _impl(new Impl) {
    const auto have = [&](const char *file) {
        return std::filesystem::is_regular_file(std::filesystem::path(folder) / "dlssnr-amd" / file);
    };
    // A 310.8.0 DLL holds the full model only
    const bool small = have("CC_SMALL_FP8.bin");
    if (!have("CC_SILVER_AARDWOLD.bin") && (full || !small))
        throw std::runtime_error(std::string("the ") + (full ? "full" : "small") + " model is missing (make neural-model)");
    if (!small) full = true;
    nr::HostDevice host;
    host.instance = d.instance;
    host.physical = d.physical;
    host.device = d.device;
    host.queue = d.queue;
    host.queue_family = d.family;
    nr::RuntimeConfig config;
    config.root = folder;
    config.width = _impl->width = uint32_t(width);
    config.height = _impl->height = uint32_t(height);
    config.colour_format = VK_FORMAT_R16G16B16A16_SFLOAT;
    config.network = full ? 0 : 1;
    _impl->runtime.reset(new nr::Runtime(host, config));
}

Network::~Network() {}

bool Network::record(VkCommandBuffer cmd, VkImage image, const Settings &s) {
    nr::ColourFrame frame;
    frame.image = image;
    frame.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    frame.width = _impl->width;
    frame.height = _impl->height;
    frame.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                  VK_IMAGE_USAGE_STORAGE_BIT;
    nr::Controls controls;
    controls.intensity = s.intensity;
    controls.local_tone = s.tone;
    controls.local_structure = s.structure;
    controls.seed_fixed = true;          // the same picture always comes out the same: no shimmer when nothing moves
    bool applied = false;
    for (int pass = 0; pass < int(s.passes); ++pass) {
        // Light and shadow only the first time: every further go would make the picture brighter
        if (pass) controls.local_tone = 0;
        // A look is a colour grade: put on more than once it washes the picture out
        controls.style = pass + 1 == int(s.passes) ? int(s.style) : 0;
        applied |= _impl->runtime->record(cmd, frame, controls).applied;
    }
    return applied;
}

float Network::milliseconds() const { return _impl->runtime->average_gpu_ms(); }
std::string Network::note() const { return _impl->runtime->network_note(); }

#elif defined(BTF_WITH_NGX)
// Implemented in src/neural/network_ngx.cpp using NVIDIA's official NGX Vulkan SDK.
#else

struct Network::Impl {};
std::vector<const char *> Network::extensions() { return {}; }
std::string Network::missing(VkPhysicalDevice) { return "this build has no DLSS 5 runtime (make neural-runtime)"; }
Network::Network(const Device &, const std::string &, int, int, bool) { throw std::runtime_error(missing(nullptr)); }
Network::~Network() {}
bool Network::record(VkCommandBuffer, VkImage, const Settings &) { return false; }
float Network::milliseconds() const { return 0; }
std::string Network::note() const { return ""; }

#endif
