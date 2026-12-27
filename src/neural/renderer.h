#pragma once

#include "neural/network.h"
#include "neural/photos.h"
#include "neural/settings.h"
#include "neural/sprites.h"
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

struct SDL_Window;

// From the game's palette indices to the finished picture: flat colours, materials, the network, the screen
class Renderer {
public:
    // window: null to draw without a screen (picture() has the result). Throws std::runtime_error.
    Renderer(SDL_Window *window, const std::string &networkFolder);
    ~Renderer();

    // pixels: columns x rows of s, times s.smooth both ways, as HdRaster draws them. palette: 16 colours, 0xRRGGBB.
    // photos: of the rooms behind, two at most; seconds: of the game, for what moves in them.
    // sprites, and the raster's owners() and numbers(): the painted figures, or null.
    // text: the menu, 320x200 bytes (see common.glsl), or null.
    void draw(const Settings &s, const uint8_t *pixels, const uint32_t *palette, const uint8_t *text,
              const std::vector<PhotoLayer> &photos = {}, float seconds = 0, Sprites *sprites = nullptr, const uint16_t *owners = nullptr,
              const std::vector<uint16_t> *numbers = nullptr);
    // Shows the last picture again
    void present();
    std::vector<uint8_t> picture(int *width, int *height);   // RGBA

    // Will the next draw() have to load the network first?
    bool mustLoad(const Settings &s) const;
    std::string networkState() const;      // for the menu: what it is doing, or why it is not
    bool networkRan() const;
    float networkMilliseconds() const;
    std::string gpu() const;

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
