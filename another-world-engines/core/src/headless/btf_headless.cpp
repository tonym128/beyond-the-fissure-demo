#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <chrono>
#include <vector>
#include <string>

#include "types.h"
#include "engine/video.h"
#include "engine/resource.h"
#include "engine/vm.h"
#include "engine/sound.h"
#include "hal/storage.h"

// Simple PPM frame dumper for 320x200 indexed framebuffer
static bool dumpFramePPM(const char *filename, const Video &video, uint8_t pageId) {
    const uint8_t *page = const_cast<Video&>(video).getPagePtr(pageId);
    if (!page) return false;

    const uint16_t *pal = video.getPaletteRGB565();

    FILE *f = fopen(filename, "wb");
    if (!f) return false;

    // PPM header: P6 (binary RGB), 320 200, maxval 255
    fprintf(f, "P6\n320 200\n255\n");

    for (int i = 0; i < AW_PAGE_BUFFER_SIZE; ++i) {
        uint8_t b = page[i];
        uint8_t c1 = (b >> 4) & 0x0F;
        uint8_t c2 = b & 0x0F;

        uint8_t colors[2] = {c1, c2};
        for (int p = 0; p < 2; ++p) {
            uint16_t rgb565 = pal[colors[p]];
            // Convert BE RGB565 to R8 G8 B8
            uint16_t val = ((rgb565 >> 8) & 0xFF) | ((rgb565 & 0xFF) << 8);
            uint8_t r = ((val >> 11) & 0x1F) * 255 / 31;
            uint8_t g = ((val >> 5) & 0x3F) * 255 / 63;
            uint8_t b_col = (val & 0x1F) * 255 / 31;
            fputc(r, f);
            fputc(g, f);
            fputc(b_col, f);
        }
    }

    fclose(f);
    return true;
}

struct InputEvent {
    uint32_t tick;
    int16_t lr;
    int16_t ud;
    bool action;
};

struct VarAnchor {
    uint32_t tick;
    uint8_t varIndex;
    int16_t expectedValue;
};

int main(int argc, char **argv) {
    uint32_t maxTicks = 100;
    bool benchmark = false;
    bool inspectVars = false;
    const char *dumpPpmFile = nullptr;
    uint8_t dumpPage = 0;
    std::vector<InputEvent> inputs;
    std::vector<VarAnchor> anchors;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) {
            maxTicks = (uint32_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--benchmark") == 0) {
            benchmark = true;
        } else if (strcmp(argv[i], "--inspect-vars") == 0) {
            inspectVars = true;
        } else if (strcmp(argv[i], "--dump-frame") == 0 && i + 2 < argc) {
            dumpPage = (uint8_t)atoi(argv[++i]);
            dumpPpmFile = argv[++i];
        } else if (strcmp(argv[i], "--anchor") == 0 && i + 3 < argc) {
            VarAnchor a;
            a.tick = (uint32_t)atoi(argv[++i]);
            a.varIndex = (uint8_t)strtoul(argv[++i], nullptr, 0);
            a.expectedValue = (int16_t)atoi(argv[++i]);
            anchors.push_back(a);
        }
    }

    printf("====================================================\n");
    printf("  Beyond the Fissure — Headless VM Execution Core   \n");
    printf("====================================================\n");

    Storage::init();

    Video video;
    if (!video.init()) {
        fprintf(stderr, "Failed to initialize Video system.\n");
        return 1;
    }

    Resource resource;
    if (!resource.init()) {
        fprintf(stderr, "Failed to initialize Resource system.\n");
        return 1;
    }
    VirtualMachine vm(video, resource);
    if (!vm.init()) {
        fprintf(stderr, "Failed to initialize VirtualMachine.\n");
        return 1;
    }

    printf("[INFO] VM Initialized (320x200, 4 Pages, 64 Tasks, 256 Registers)\n");
    printf("[INFO] Executing simulation for %u ticks...\n", maxTicks);

    auto startTime = std::chrono::high_resolution_clock::now();

    for (uint32_t tick = 0; tick < maxTicks; ++tick) {
        // Dispatch any anchors for this tick
        for (const auto &a : anchors) {
            if (a.tick == tick) {
                int16_t actual = vm.getVariable(a.varIndex);
                if (actual != a.expectedValue) {
                    fprintf(stderr, "[FAIL] Anchor at tick %u for var[0x%02X]: expected %d, got %d\n",
                            tick, a.varIndex, a.expectedValue, actual);
                    return 2;
                } else {
                    printf("[PASS] Anchor verified at tick %u: var[0x%02X] == %d\n",
                           tick, a.varIndex, actual);
                }
            }
        }

        vm.runFrame();
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = endTime - startTime;

    double ticksPerSec = maxTicks / (elapsed.count() > 0 ? elapsed.count() : 0.000001);
    printf("[DONE] Completed %u ticks in %.4f seconds (%.1f ticks/sec)\n",
           maxTicks, elapsed.count(), ticksPerSec);

    if (benchmark) {
        printf("\n--- Performance Benchmarking ---\n");
        printf("  Throughput: %.1f simulated ticks/second\n", ticksPerSec);
        printf("  Tick time:  %.3f microseconds/tick\n", (elapsed.count() * 1e6) / maxTicks);
        if (ticksPerSec >= 1000.0) {
            printf("  [PASS] Throughput exceeds KPI constraint (>= 1,000 ticks/sec)\n");
        } else {
            printf("  [WARN] Throughput below target constraint\n");
        }
    }

    if (inspectVars) {
        printf("\n--- Non-Zero Variable Registers ---\n");
        for (int v = 0; v < VM_NUM_VARIABLES; ++v) {
            int16_t val = vm.getVariable((uint8_t)v);
            if (val != 0) {
                printf("  var[0x%02X] = %d (0x%04X)\n", v, val, (uint16_t)val);
            }
        }
    }

    if (dumpPpmFile) {
        printf("[INFO] Dumping framebuffer page %u to %s ...\n", dumpPage, dumpPpmFile);
        if (dumpFramePPM(dumpPpmFile, video, dumpPage)) {
            printf("  [PASS] Frame dumped successfully.\n");
        } else {
            fprintf(stderr, "  [FAIL] Failed to dump frame.\n");
            return 3;
        }
    }

    return 0;
}
