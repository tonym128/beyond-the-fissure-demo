#pragma once

#include "neural/settings.h"
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

// The DLSS 5 neural rendering network, run by the DLSSNR-AMD runtime (docs/NEURAL.md). A build without that
// runtime has the same class, which says so when asked to start.
class Network {
public:
    // What it needs from the device beyond Vulkan 1.3; missing: why it cannot run on this one
    static std::vector<const char *> extensions();
    static std::string missing(VkPhysicalDevice physical);

    struct Device {
        VkInstance instance;
        VkPhysicalDevice physical;
        VkDevice device;
        VkQueue queue;
        uint32_t family;
    };
    // Takes seconds: weights are uploaded and shaders compiled. Throws std::runtime_error with the reason.
    // folder: holds dlssnr-amd/ with the shaders and the model.
    Network(const Device &device, const std::string &folder, int width, int height, bool full);
    ~Network();

    // Records the network onto an RGBA16F picture in the GENERAL layout; false if it did nothing
    bool record(VkCommandBuffer cmd, VkImage image, const Settings &s);
    float milliseconds() const;
    std::string note() const;      // why it runs another model than it was asked for

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
