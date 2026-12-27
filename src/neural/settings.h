#pragma once

#include <string>

// How the picture is made. Everything here can be set in neural.ini, on the command line
// (--set key=value) and in the menu (Tab); settings.cpp says what each one does.
struct Settings {
    float neural = 1;          // the network, on or off
    float strength = 1;        // how much of what it changes is shown
    float intensity = 1;       // how much it is asked to change
    float passes = 1;          // how often it runs, each time on its own answer
    float style = 0;
    float tone = 1;
    float structure = 1;
    float model = 0;
    float height = 1080;       // lines the game is drawn in, and the network runs at
    float smooth = 2;          // each pixel is drawn this many times across and down
    float texture = 0.5f;
    float relief = 0.5f;
    float light = 0.5f;
    float grain = 0.15f;
    float photo = 1;           // the repainted backgrounds, where there are any
    float motion = 1;          // water, lava and mist in them
    float figures = 1;         // the repainted people, animals and things
    float glow = 0.5f;         // of what shines
    float keep = 0.8f;         // how far light and colours stay as painted
    float compare = 0;

    // The size of the picture. The network wants even numbers.
    int rows() const { return int(height); }
    int columns() const { return int(height * 1.6f) & ~1; }
};

struct Setting {
    const char *key, *label;
    float Settings::*value;
    float low, high, step;
    const char *names;         // for a choice: its values, separated by '|'
    const char *help;
};

extern const Setting SETTINGS[];
extern const int NUM_SETTINGS;

// "off", "light", "medium", "strong", "real": sets how much is done, and leaves size and model alone
bool applyPreset(Settings &s, const std::string &name);
const char *presetName(const Settings &s);          // "custom" if it is none of them
const char *nextPreset(const Settings &s, int by);

// key=value, with the names of a choice or a number; out of range is moved into range
bool setSetting(Settings &s, const std::string &key, const std::string &value);
std::string settingText(const Settings &s, const Setting &which);
void stepSetting(Settings &s, const Setting &which, int by);

std::string settingsPath();                         // ~/.config/beyond-the-fissure/neural.ini
void loadSettings(Settings &s, const std::string &path);
bool saveSettings(const Settings &s, const std::string &path);
