#include "neural/settings.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const Setting SETTINGS[] = {
    {"neural", "Neural rendering", &Settings::neural, 0, 1, 1, "off|on", "The DLSS 5 network, on or off"},
    {"strength", "Strength", &Settings::strength, 0, 2, 0.1f, nullptr, "How much of its change is shown; above 1 exaggerates it. Costs nothing"},
    {"intensity", "Intensity", &Settings::intensity, 0, 2, 0.1f, nullptr, "How much the network is asked to change. Costs nothing"},
    {"passes", "Passes", &Settings::passes, 1, 3, 1, nullptr, "Runs it again on its own answer: stronger each time, and each costs the full time"},
    {"style", "Style", &Settings::style, 0, 2, 1, "standard|natural|cinematic", "The network's own looks"},
    {"tone", "Light and shadow", &Settings::tone, 0, 2, 0.1f, nullptr, "How far it relights the scene"},
    {"structure", "Fine detail", &Settings::structure, 0, 2, 0.1f, nullptr, "How much surface detail it adds"},
    {"keep", "Keep colours", &Settings::keep, 0, 1, 0.1f, nullptr, "Takes its fine detail, and less of what it does to light and colours"},
    {"model", "Model", &Settings::model, 0, 1, 1, "small|full", "small is faster; full changes more"},
    {"height", "Resolution", &Settings::height, 720, 2160, 360, nullptr, "Lines the game is drawn in: 720, 1080, 1440, 1800 or 2160"},
    {"smooth", "Edge smoothing", &Settings::smooth, 1, 3, 1, nullptr, "Draws each pixel this many times across and down"},
    {"photo", "Photo scenery", &Settings::photo, 0, 1, 1, "off|on", "Backgrounds repainted as photographs, where there are any"},
    {"motion", "Moving scenery", &Settings::motion, 0, 2, 0.25f, nullptr, "Water, lava and mist in the photographs move; 0 keeps them still"},
    {"figures", "Photo figures", &Settings::figures, 0, 1, 1, "off|on", "People, animals and things repainted as photographs"},
    {"glow", "Glow", &Settings::glow, 0, 1, 0.1f, nullptr, "How brightly beams, portals and sparks shine"},
    {"texture", "Surface texture", &Settings::texture, 0, 1, 0.1f, nullptr, "Gives flat colours a rough surface before the network sees them"},
    {"relief", "Relief", &Settings::relief, 0, 1, 0.1f, nullptr, "Rounds shapes off with light and shade"},
    {"light", "Light spill", &Settings::light, 0, 1, 0.1f, nullptr, "Lets bright things light what is around them"},
    {"grain", "Film grain", &Settings::grain, 0, 1, 0.05f, nullptr, "Added last, over everything"},
    {"compare", "Compare", &Settings::compare, 0, 1, 1, "off|on", "The original flat picture on the left half"},
};
const int NUM_SETTINGS = sizeof SETTINGS / sizeof *SETTINGS;

namespace {
struct Preset {
    const char *name;
    float neural, strength, intensity, passes, style, tone, structure, texture, relief, light, grain, photo, keep;
};
const Preset PRESETS[] = {
    {"off",    0, 1.0f, 1.0f, 1, 0, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.00f, 0, 0},
    {"light",  1, 0.6f, 0.7f, 1, 0, 1.0f, 1.0f, 0.3f, 0.3f, 0.3f, 0.05f, 1, 0.8f},
    {"medium", 1, 1.0f, 1.0f, 1, 0, 1.0f, 1.0f, 0.5f, 0.5f, 0.5f, 0.15f, 1, 0.8f},
    {"strong", 1, 1.0f, 1.5f, 2, 0, 1.2f, 1.3f, 0.7f, 0.7f, 0.7f, 0.15f, 1, 0.5f},
    {"real",   1, 1.0f, 1.0f, 2, 0, 1.0f, 1.2f, 0.8f, 0.9f, 0.6f, 0.10f, 1, 0.8f},
};
const int NUM_PRESETS = sizeof PRESETS / sizeof *PRESETS;

void put(Settings &s, const Preset &p) {
    s.neural = p.neural; s.strength = p.strength; s.intensity = p.intensity; s.passes = p.passes; s.style = p.style;
    s.tone = p.tone; s.structure = p.structure; s.texture = p.texture; s.relief = p.relief; s.light = p.light;
    s.grain = p.grain;
    s.photo = s.figures = p.photo;
    s.glow = p.light;
    s.keep = p.keep;
}

int presetIndex(const Settings &s) {
    for (int i = 0; i < NUM_PRESETS; ++i) {
        Settings t = s;
        put(t, PRESETS[i]);
        bool same = true;
        for (const Setting &x : SETTINGS) same &= std::fabs(t.*x.value - s.*x.value) < 0.001f;
        if (same) return i;
    }
    return -1;
}

float inRange(const Setting &x, float v) {
    if (!std::isfinite(v)) v = x.low;
    v = x.low + std::round((v - x.low) / x.step) * x.step;
    return std::min(std::max(v, x.low), x.high);
}

std::string trim(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
}

bool applyPreset(Settings &s, const std::string &name) {
    for (const Preset &p : PRESETS) if (name == p.name) { put(s, p); return true; }
    return false;
}

const char *presetName(const Settings &s) {
    const int i = presetIndex(s);
    return i < 0 ? "custom" : PRESETS[i].name;
}

const char *nextPreset(const Settings &s, int by) {
    const int i = presetIndex(s);
    if (i < 0) return PRESETS[by > 0 ? NUM_PRESETS - 1 : 1].name;
    return PRESETS[(i + by + NUM_PRESETS) % NUM_PRESETS].name;
}

bool setSetting(Settings &s, const std::string &key, const std::string &value) {
    if (key == "preset") return applyPreset(s, value) || value == "custom";
    for (const Setting &x : SETTINGS) {
        if (key != x.key) continue;
        if (x.names) {
            std::string names = x.names;
            for (int i = 0; !names.empty(); ++i) {
                const size_t bar = names.find('|');
                if (value == names.substr(0, bar)) { s.*x.value = float(i); return true; }
                names = bar == std::string::npos ? "" : names.substr(bar + 1);
            }
        }
        char *end;
        const float v = strtof(value.c_str(), &end);
        if (end == value.c_str() || *end) return false;
        s.*x.value = inRange(x, v);
        return true;
    }
    return false;
}

std::string settingText(const Settings &s, const Setting &x) {
    const float v = s.*x.value;
    if (x.names) {
        std::string names = x.names;
        for (int i = int(v); i > 0; --i) names = names.substr(names.find('|') + 1);
        return names.substr(0, names.find('|'));
    }
    char text[32];
    snprintf(text, sizeof text, x.step >= 1 ? "%.0f" : x.step < 0.1f ? "%.2f" : "%.1f", v);
    return text;
}

void stepSetting(Settings &s, const Setting &x, int by) {
    float v = s.*x.value + by * x.step;
    if (x.names) v = v > x.high ? x.low : v < x.low ? x.high : v;
    s.*x.value = inRange(x, v);
}

std::string settingsPath() {
#ifdef _WIN32
    const char *appdata = getenv("APPDATA"), *local = getenv("LOCALAPPDATA");
    const std::string base = appdata && *appdata ? appdata : local && *local ? local : ".";
    return base + "/beyond-the-fissure/neural.ini";
#else
    const char *config = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    const std::string base = config && *config ? config : std::string(home ? home : ".") + "/.config";
    return base + "/beyond-the-fissure/neural.ini";
#endif
}

void loadSettings(Settings &s, const std::string &path) {
    std::ifstream in(path);
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
        line = trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || !setSetting(s, trim(line.substr(0, eq)), trim(line.substr(eq + 1))))
            fprintf(stderr, "[WARN] %s:%d is not a setting: %s\n", path.c_str(), number, line.c_str());
    }
}

bool saveSettings(const Settings &s, const std::string &path) {
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    const std::string part = path + ".part";
    {
        std::ofstream out(part);
        out << "# Beyond the Fissure, neural version. The menu (Tab) writes this file when it closes.\n"
               "# preset = off, light, medium, strong or real sets everything but model, resolution, smoothing\n"
               "# and compare; lines after it change single values.\n\n";
        if (strcmp(presetName(s), "custom")) out << "preset = " << presetName(s) << "\n";
        for (const Setting &x : SETTINGS) {
            out << "\n# " << x.help << (x.names ? std::string(": ") + x.names : "") << "\n";
            out << x.key << " = " << settingText(s, x) << "\n";
        }
        if (!out.flush()) return false;
    }
    std::filesystem::rename(part, path, error);
    return !error;
}
