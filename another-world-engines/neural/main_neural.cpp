// Beyond the Fissure with neural rendering: the same game, its shapes drawn sharp at full size, given
// materials and light, and handed to the DLSS 5 network. See docs/NEURAL.md.
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits.h>
#include <memory>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "engine/resource.h"
#include "engine/sound.h"
#include "engine/staticres.h"
#include "engine/video.h"
#include "engine/vm.h"
#include "hal/storage.h"
#include "neural/hd_raster.h"
#include "neural/photos.h"
#include "neural/renderer.h"
#include "neural/settings.h"
#include "neural/sprites.h"

namespace {
const int COLUMNS = 320, ROWS = 200;

void mix(void *user, Uint8 *stream, int len) { static_cast<Sound *>(user)->mixAudio(reinterpret_cast<int16_t *>(stream), len / 2); }

// The menu, and short messages, drawn in the game's own letters on a screen of its own
struct Overlay {
    std::vector<uint8_t> text = std::vector<uint8_t>(COLUMNS * ROWS, 0);
    bool open = false;
    int line = 0;                 // 0: the preset; then SETTINGS
    uint32_t messageUntil = 0;
    std::string message;

    void box(int x, int y, int w, int h) {
        for (int j = std::max(y, 0); j < std::min(y + h, ROWS); ++j)
            for (int i = std::max(x, 0); i < std::min(x + w, COLUMNS); ++i) text[j * COLUMNS + i] = 1;
    }
    void write(int x, int y, const std::string &s, uint8_t colour) {
        for (char c : s) {
            if (c < 0x20 || c > 0x7E) c = '?';
            for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i)
                if (AW_FONT_8X8[(c - 0x20) * 8 + j] & (0x80 >> i) && x + i < COLUMNS && y + j < ROWS) text[(y + j) * COLUMNS + x + i] = colour;
            x += 8;
        }
    }
    // Broken at spaces to 37 letters a line
    void paragraph(int x, int y, std::string s, uint8_t colour, int lines) {
        for (; lines > 0 && !s.empty(); --lines, y += 9) {
            size_t cut = s.size();
            if (cut > 37) { cut = s.rfind(' ', 37); if (cut == std::string::npos || !cut) cut = 37; }
            write(x, y, s.substr(0, cut), colour);
            s = s.substr(std::min(s.size(), cut + (cut < s.size() && s[cut] == ' ')));
        }
    }
    void say(const std::string &s) { message = s; messageUntil = SDL_GetTicks() + 2500; }

    // What to show, or null
    const uint8_t *draw(const Settings &s, const Renderer &r) {
        std::fill(text.begin(), text.end(), 0);
        if (open) {
            box(8, 4, 304, 192);
            write(12, 7, "AMOUNT", line == 0 ? 3 : 2);
            write(172, 7, std::string("< ") + presetName(s) + " >", line == 0 ? 3 : 2);
            // Fifteen at a time, moved along so that the chosen one is among them
            const int most = 15, first = std::clamp(line - 1 - most / 2, 0, std::max(NUM_SETTINGS - most, 0));
            for (int i = first; i < std::min(first + most, NUM_SETTINGS); ++i) {
                const uint8_t c = line == i + 1 ? 3 : 2;
                const int y = 18 + (i - first) * 10;
                write(12, y, SETTINGS[i].label, c);
                write(172, y, "< " + settingText(s, SETTINGS[i]) + " >", c);
            }
            if (first > 0) write(296, 18, "^", 2);
            if (first + most < NUM_SETTINGS) write(296, 18 + (most - 1) * 10, "v", 2);
            paragraph(12, 171, line ? SETTINGS[line - 1].help : "Everything at once: off, light, medium, strong or real", 3, 2);
            char state[400];
            if (r.networkRan()) snprintf(state, sizeof state, "DLSS 5 running, %.1f ms a picture", r.networkMilliseconds());
            else snprintf(state, sizeof state, "DLSS 5: %s", r.networkState().c_str());
            paragraph(12, 188, state, 2, 1);
        } else if (messageUntil) {
            const int w = std::min<int>(304, int(message.size()) * 8 + 8);
            box(8, 8, w, 14);
            write(12, 11, message, 2);
        } else {
            return nullptr;
        }
        return text.data();
    }
    bool expire() {
        if (!messageUntil || SDL_GetTicks() < messageUntil) return false;
        messageUntil = 0;
        return true;
    }
};

void readPalette(const Video &video, uint32_t *out) {
    for (int i = 0; i < 16; ++i) {
        const uint16_t be = video.getPaletteRGB565()[i], c = uint16_t(be >> 8 | be << 8);
        out[i] = uint32_t((c >> 11) * 255 / 31) << 16 | uint32_t((c >> 5 & 63) * 255 / 63) << 8 | uint32_t((c & 31) * 255 / 31);
    }
}

std::filesystem::path executableDir() {
    std::error_code error;
#ifdef _WIN32
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len > 0 && len < MAX_PATH) return std::filesystem::path(path).parent_path();
    return std::filesystem::current_path(error);
#else
    return std::filesystem::read_symlink("/proc/self/exe", error).parent_path();
#endif
}

std::string networkFolder(const std::string &given) {
    if (!given.empty()) return given;
    if (const char *e = getenv("BTF_NEURAL_DIR")) return e;
    std::error_code error;
    const auto self = executableDir();
    for (const auto &p : {self / "neural", self.parent_path() / ".dev/neural/root"}) {
        if (std::filesystem::is_directory(p / "dlssnr-amd", error) ||
            std::filesystem::is_regular_file(p / "nvngx_dlssnr.dll", error) ||
            std::filesystem::is_regular_file(p / "libnvidia-ngx.so", error))
            return p.string();
    }
    return (self.parent_path() / ".dev/neural/root").string();
}

int usage(const char *name) {
    printf("Beyond the Fissure, with neural rendering\nUsage: %s [options]\n"
           "  --amount <name>     off, light, medium, strong or real\n"
           "  --set <key>=<value> One setting (below); can be repeated\n"
           "  --part <id>         Start at a part (16001 prologue, 16002 Stage 1, ... 16008 ending)\n"
           "  --fullscreen, -f    Fill the screen\n"
           "  --config <file>     Read and write settings there, not in %s\n"
           "  --network <folder>  Where dlssnr-amd/ is, with the runtime's shaders and your model\n"
           "  --snapshot <file>   No window: play --ticks ticks without a touch, write the picture (PPM) and stop\n"
           "  --ticks <n>         For --snapshot, 50 a second (default 500)\n"
           "  --menu              For --snapshot, with the menu open\n"
           "  --replay <file>     No window: play what whole_game_test_runner --trace wrote down\n"
           "  --film <file>       For --replay: the original beside this, raw RGBA, and the sound in <file>.pcm\n"
           "  --examples <file>   For --replay: a list of ticks to write as examples for training, into the folder --film\n"
           "  --stills <file>     For --replay: a list of pictures to write, by number, into the folder --film\n"
           "  --measure           For --replay: how long each picture takes\n"
           "  --from, --to <n>    For --film and --measure, only these ticks\n\nSettings:\n", name, settingsPath().c_str());
    for (int i = 0; i < NUM_SETTINGS; ++i) {
        const Setting &x = SETTINGS[i];
        char range[64];
        if (x.names) snprintf(range, sizeof range, "%s", x.names);
        else snprintf(range, sizeof range, "%g to %g", x.low, x.high);
        printf("  %-10s %-28s %s\n", x.key, range, x.help);
    }
    printf("\nIn the game: Tab opens the menu, F1 switches the network, F2 changes the amount, F3 compares.\n"
           "Arrows / WASD move, Space / Enter / Z act, R restarts the scene, F / F11 fill the screen, Esc quits.\n");
    return 0;
}

void writePicture(const std::string &path, const char *kind, int w, int h, const std::vector<uint8_t> &bytes) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("Cannot write " + path);
    fprintf(f, "%s\n%d %d\n255\n", kind, w, h);
    fwrite(bytes.data(), 1, bytes.size(), f);
    fclose(f);
}

// Examples to train a network with: for every tick that `list` names, the picture as the game draws it (flat), the same with
// the photographs of its rooms (photo), and what is drawn over the room (mask: 255, letters 128); and index.txt about them
int examples(const std::string &trace, const std::string &list, const std::string &dir, VirtualMachine &vm, Video &video, Sound &sound,
             HdRaster &raster, const std::string &folder, Settings s, const std::function<std::vector<PhotoLayer>()> &behind, Sprites &sprites) {
    std::set<int> wanted;
    std::ifstream in(list);
    for (int t; in >> t;) wanted.insert(t);
    const std::unique_ptr<FILE, int (*)(FILE *)> keys(popen(("gzip -dc '" + trace + "'").c_str(), "r"), pclose);
    std::ofstream index(dir + "/index.txt");
    if (!keys || !index || wanted.empty()) { fprintf(stderr, "Cannot open the replay, the list or the folder\n"); return 1; }
    Renderer renderer(nullptr, folder);
    applyPreset(s, "off");
    Settings withPhotos = s;
    withPhotos.photo = 1;
    withPhotos.figures = 0;
    vm.setupPart(16001);
    std::vector<uint8_t> skip(AW_PAGE_BUFFER_SIZE + 32);
    uint8_t head[3];
    for (int tick = 0; !wanted.empty() && tick <= *wanted.rbegin() && fread(head, 1, 3, keys.get()) == 3; ++tick) {
        if (head[2] && fread(skip.data(), 1, skip.size(), keys.get()) != skip.size()) break;
        const int k = head[1];
        vm.updateInput(int16_t((k & 1) - (k >> 1 & 1)), int16_t((k >> 2 & 1) - (k >> 3 & 1)), k >> 4 & 1);
        vm.runFrame();
        int16_t samples[882];
        sound.mixAudio(samples, 882);
        if (!wanted.count(tick)) continue;
        uint32_t palette[16];
        readPalette(video, palette);
        char name[16];
        snprintf(name, sizeof name, "/%06d", tick);
        int w = 0, h = 0;
        for (const Settings *which : {&s, &withPhotos}) {
            renderer.draw(*which, raster.shown(), palette, nullptr, behind(), tick / 50.f, &sprites, raster.owners(), &raster.numbers());
            const std::vector<uint8_t> rgba = renderer.picture(&w, &h);
            std::vector<uint8_t> rgb(size_t(w) * h * 3);
            for (size_t i = 0; i < size_t(w) * h; ++i) memcpy(&rgb[i * 3], &rgba[i * 4], 3);
            writePicture(dir + name + (which == &s ? "-flat.ppm" : "-photo.ppm"), "P6", w, h, rgb);
        }
        std::vector<uint8_t> mask(size_t(w) * h);
        const int n = raster.width() / w;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const uint8_t c = raster.shown()[size_t(y) * n * raster.width() + size_t(x) * n];
            mask[size_t(y) * w + x] = c & HdRaster::TEXT ? 128 : c & HdRaster::DRAWN ? 255 : 0;
        }
        writePicture(dir + name + "-mask.pgm", "P5", w, h, mask);
        index << tick << ' ' << vm.getCurrentPart() << ' ' << behind().size();
        for (const HdRaster::Room &room : raster.rooms()) index << ' ' << std::hex << room.hash << std::dec;
        index << '\n';
    }
    return 0;
}

// Of a game that was written down, the pictures (counted from its start) that `list` names, as <dir>/<number>.ppm
int stills(const std::string &trace, const std::string &list, const std::string &dir, VirtualMachine &vm, Video &video, Sound &sound,
           HdRaster &raster, const std::string &folder, const Settings &s, const std::function<std::vector<PhotoLayer>()> &behind, Sprites &sprites) {
    std::set<int> wanted;
    std::ifstream in(list);
    for (int n; in >> n;) wanted.insert(n);
    const std::unique_ptr<FILE, int (*)(FILE *)> keys(popen(("gzip -dc '" + trace + "'").c_str(), "r"), pclose);
    if (!keys || wanted.empty()) { fprintf(stderr, "Cannot open the replay or the list\n"); return 1; }
    Renderer renderer(nullptr, folder);
    vm.setupPart(16001);
    std::vector<uint8_t> skip(AW_PAGE_BUFFER_SIZE + 32);
    uint8_t head[3];
    for (int tick = 0; !wanted.empty() && fread(head, 1, 3, keys.get()) == 3; ++tick) {
        if (head[2] && fread(skip.data(), 1, skip.size(), keys.get()) != skip.size()) break;
        const int k = head[1];
        vm.updateInput(int16_t((k & 1) - (k >> 1 & 1)), int16_t((k >> 2 & 1) - (k >> 3 & 1)), k >> 4 & 1);
        vm.runFrame();
        int16_t samples[882];
        sound.mixAudio(samples, 882);
        if (raster.pictures() < *wanted.begin()) continue;
        const int name = *wanted.begin();
        while (!wanted.empty() && *wanted.begin() <= raster.pictures()) wanted.erase(wanted.begin());
        uint32_t palette[16];
        readPalette(video, palette);
        renderer.draw(s, raster.shown(), palette, nullptr, behind(), tick / 50.f, &sprites, raster.owners(), &raster.numbers());
        int w = 0, h = 0;
        const std::vector<uint8_t> rgba = renderer.picture(&w, &h);
        std::vector<uint8_t> rgb(size_t(w) * h * 3);
        for (size_t i = 0; i < size_t(w) * h; ++i) memcpy(&rgb[i * 3], &rgba[i * 4], 3);
        writePicture(dir + "/" + std::to_string(name) + ".ppm", "P6", w, h, rgb);
    }
    fprintf(stderr, "DLSS 5: %s, %.1f ms\n", renderer.networkState().c_str(), renderer.networkMilliseconds());
    return 0;
}

// What every picture of a game that was written down costs, drawn one straight after the other
int measure(const std::string &trace, int first, int last, VirtualMachine &vm, Video &video, Sound &sound,
            HdRaster &raster, const std::string &folder, const Settings &s, const std::function<std::vector<PhotoLayer>()> &behind, Sprites &sprites) {
    const std::unique_ptr<FILE, int (*)(FILE *)> keys(popen(("gzip -dc '" + trace + "'").c_str(), "r"), pclose);
    if (!keys) { fprintf(stderr, "Cannot open the replay\n"); return 1; }
    Renderer renderer(nullptr, folder);
    vm.setupPart(16001);
    std::vector<uint8_t> skip(AW_PAGE_BUFFER_SIZE + 32);
    std::vector<std::pair<double, int>> cost;
    double game = 0, network = 0, since = 0;
    uint8_t head[3];
    for (int tick = 0, seen = 0; tick < last && fread(head, 1, 3, keys.get()) == 3; ++tick) {
        if (head[2] && fread(skip.data(), 1, skip.size(), keys.get()) != skip.size()) break;
        const int k = head[1];
        const auto start = std::chrono::steady_clock::now();
        const auto spent = [&]() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
        vm.updateInput(int16_t((k & 1) - (k >> 1 & 1)), int16_t((k >> 2 & 1) - (k >> 3 & 1)), k >> 4 & 1);
        vm.runFrame();
        since += spent();
        if (raster.pictures() != seen && tick >= first) {
            game += since;
            uint32_t palette[16];
            readPalette(video, palette);
            const auto now = std::chrono::steady_clock::now();
            renderer.draw(s, raster.shown(), palette, nullptr, behind(), tick / 50.f, &sprites, raster.owners(), &raster.numbers());
            cost.push_back({since + std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count(), tick});
            network += renderer.networkMilliseconds();
        }
        if (raster.pictures() != seen) since = 0;
        seen = raster.pictures();
        int16_t samples[882];
        sound.mixAudio(samples, 882);
    }
    if (cost.empty()) { fprintf(stderr, "No pictures there\n"); return 1; }
    cost.erase(cost.begin());                // the first one waits for the driver
    if (cost.empty()) return 1;
    const double n = double(cost.size());
    double all = 0;
    int late = 0;
    for (const auto &c : cost) { all += c.first; late += c.first > 40; }
    std::sort(cost.begin(), cost.end());
    printf("%d pictures at %dx%d, %s, DLSS 5: %s\n", int(n), s.columns(), s.rows(), presetName(s), renderer.networkState().c_str());
    printf("each: %.1f ms, of which the game and its shapes %.1f and the network %.1f; 95%% within %.1f, 99%% within %.1f, worst %.1f (tick %d); %d took over 40 ms\n",
           all / n, game / n, network / n, cost[size_t(n * 0.95)].first, cost[size_t(n * 0.99)].first, cost.back().first, cost.back().second, late);
    return 0;
}

// Plays a game that was written down (tests/harness.h, traceTick), checks that it goes the same way, and films it
int record(const std::string &trace, const std::string &path, int first, int last, VirtualMachine &vm, Video &video, Sound &sound,
           HdRaster &raster, const std::string &folder, const Settings &s, const std::function<std::vector<PhotoLayer>()> &behind, Sprites &sprites) {
    const std::unique_ptr<FILE, int (*)(FILE *)> in(popen(("gzip -dc '" + trace + "'").c_str(), "r"), pclose);
    const std::unique_ptr<FILE, int (*)(FILE *)> out(path.empty() ? nullptr : fopen(path.c_str(), "wb"), [](FILE *f) { return f ? fclose(f) : 0; });
    const std::unique_ptr<FILE, int (*)(FILE *)> heard(path.empty() ? nullptr : fopen((path + ".pcm").c_str(), "wb"), [](FILE *f) { return f ? fclose(f) : 0; });
    if (!in || (!path.empty() && (!out || !heard))) { fprintf(stderr, "Cannot open the replay or the film\n"); return 1; }
    std::unique_ptr<Renderer> renderer;
    vm.setupPart(16001);
    std::vector<uint8_t> want(AW_PAGE_BUFFER_SIZE + 32);
    uint8_t head[3];
    int tick = 0, wrong = 0, pictures = 0;
    for (; tick < last && fread(head, 1, 3, in.get()) == 3; ++tick) {
        if (head[2] && fread(want.data(), 1, want.size(), in.get()) != want.size()) break;
        const int k = head[1];
        vm.updateInput(int16_t((k & 1) - (k >> 1 & 1)), int16_t((k >> 2 & 1) - (k >> 3 & 1)), k >> 4 & 1);
        vm.runFrame();
        int16_t samples[882];
        sound.mixAudio(samples, 882);
        wrong += vm.getCurrentPart() != 16000 + head[0] || memcmp(video.getPagePtr(0xFE), want.data(), AW_PAGE_BUFFER_SIZE) != 0;
        if (!out || tick < first) continue;
        fwrite(samples, 2, 882, heard.get());
        if (tick % 2) continue;
        if (!renderer) renderer.reset(new Renderer(nullptr, folder));
        uint32_t palette[16];
        readPalette(video, palette);
        renderer->draw(s, raster.shown(), palette, nullptr, behind(), tick / 50.f, &sprites, raster.owners(), &raster.numbers());
        int w, h;
        const std::vector<uint8_t> right = renderer->picture(&w, &h);
        std::vector<uint32_t> row(size_t(w) * 2);
        const uint8_t *page = video.getPagePtr(0xFE);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int px = x * 320 / w, i = (y * 200 / h) * 320 + px;
                const uint32_t c = palette[page[i / 2] >> (px & 1 ? 0 : 4) & 15];
                row[x] = 0xFF000000u | (c & 255) << 16 | (c & 0xFF00) | c >> 16;
            }
            memcpy(&row[w], &right[size_t(y) * w * 4], size_t(w) * 4);
            if (fwrite(row.data(), 4, row.size(), out.get()) != row.size()) { fprintf(stderr, "Cannot write the film\n"); return 1; }
        }
        ++pictures;
    }
    fprintf(stderr, "%d ticks, %d not as written down; %d pictures filmed. DLSS 5: %s\n", tick, wrong, pictures, renderer ? renderer->networkState().c_str() : "not asked");
    return wrong != 0;
}

struct Quit {
    ~Quit() { SDL_Quit(); }
};

int play(int argc, char **argv) {
    std::string config = settingsPath(), folder, snapshot, amount;
    std::vector<std::string> single;
    uint16_t part = 16001;
    bool fullscreen = false, menu = false, measured = false;
    int ticks = 500, from = 0, to = INT_MAX;
    std::string replay, film, list, chosen;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--help" || a == "-h") return usage(argv[0]);
        else if (a == "--fullscreen" || a == "-f") fullscreen = true;
        else if (a == "--menu") menu = true;
        else if (a == "--measure") measured = true;
        else if (a == "--amount" && more) amount = argv[++i];
        else if (a == "--set" && more) single.push_back(argv[++i]);
        else if (a == "--part" && more) part = uint16_t(atoi(argv[++i]));
        else if (a == "--config" && more) config = argv[++i];
        else if (a == "--network" && more) folder = argv[++i];
        else if (a == "--snapshot" && more) snapshot = argv[++i];
        else if (a == "--replay" && more) replay = argv[++i];
        else if (a == "--film" && more) film = argv[++i];
        else if (a == "--examples" && more) list = argv[++i];
        else if (a == "--stills" && more) chosen = argv[++i];
        else if (a == "--from" && more) from = atoi(argv[++i]);
        else if (a == "--to" && more) to = atoi(argv[++i]);
        else if (a == "--ticks" && more) ticks = atoi(argv[++i]);
        else { fprintf(stderr, "Unknown option: %s (see --help)\n", argv[i]); return 2; }
    }
    Settings settings;
    loadSettings(settings, config);
    if (!amount.empty() && !applyPreset(settings, amount)) {
        fprintf(stderr, "--amount is off, light, medium, strong or real\n");
        return 2;
    }
    for (const std::string &s : single) {
        const size_t eq = s.find('=');
        if (eq == std::string::npos || !setSetting(settings, s.substr(0, eq), s.substr(eq + 1))) {
            fprintf(stderr, "Not a setting: %s (see --help)\n", s.c_str());
            return 2;
        }
    }

    Storage::init();
    Video video;
    Resource resource;
    if (!video.init() || !resource.init()) {
        fprintf(stderr, "Cannot load the game (is data/memlist.bin here?)\n");
        return 1;
    }
    VirtualMachine vm(video, resource);
    if (!vm.init()) return 1;
    Sound sound(resource);
    sound.init();
    vm.attachSound(&sound);
    HdRaster raster(settings.columns() * int(settings.smooth), settings.rows() * int(settings.smooth));
    video.setSink(&raster);
    raster.setVideo(&video);
    folder = networkFolder(folder);
    Photos photos(folder + "/photos");
    Sprites sprites(folder + "/sprites");
    // Reads what is wanted at once, not when it is first seen: at the start, and when the menu turns it on
    bool figuresRead = false, photosRead = false;
    const auto readPaintings = [&] {
        if (settings.figures > 0 && !figuresRead) { figuresRead = true; sprites.readAll(); }
        if (settings.photo > 0 && !photosRead) { photosRead = true; photos.readAll(); }
        raster.setFigures(settings.figures > 0 && sprites.count() ? &sprites : nullptr);
    };
    readPaintings();
    const auto behindNow = [&]() {
        std::vector<PhotoLayer> found;
        uint32_t now[16];
        uint8_t rgb[16][3];
        readPalette(video, now);
        for (int i = 0; i < 48; ++i) rgb[i / 3][i % 3] = uint8_t(now[i / 3] >> (i % 3 * 8));
        for (const HdRaster::Room &r : raster.rooms()) {
            bool exact = false;
            if (const Photo *p = photos.find(r.hash, r.page.data(), &exact, rgb)) found.push_back({p, exact, r.dy, r.top, r.bottom});
        }
        return found;
    };
    uint32_t palette[16];

    if (!snapshot.empty()) {
        vm.setupPart(part);
        for (int i = 0; i < ticks && !vm.isHalted(); ++i) vm.runFrame();
        Renderer renderer(nullptr, folder);
        readPalette(video, palette);
        // Twice: the network's time is known only once a picture is finished
        Overlay overlay;
        overlay.open = menu;
        const auto behind = behindNow();
        for (int i = 0; i < 2; ++i) renderer.draw(settings, raster.shown(), palette, overlay.draw(settings, renderer), behind, ticks / 50.f, &sprites, raster.owners(), &raster.numbers());
        int w, h;
        const std::vector<uint8_t> rgba = renderer.picture(&w, &h);
        FILE *f = fopen(snapshot.c_str(), "wb");
        if (!f) { perror(snapshot.c_str()); return 1; }
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (size_t i = 0; i < rgba.size(); i += 4) fwrite(&rgba[i], 1, 3, f);
        if (fclose(f)) { perror(snapshot.c_str()); return 1; }
        printf("%s: %dx%d on %s, DLSS 5: %s\n", snapshot.c_str(), w, h, renderer.gpu().c_str(), renderer.networkState().c_str());
        return 0;
    }

    if (!replay.empty() && !chosen.empty()) return stills(replay, chosen, film, vm, video, sound, raster, folder, settings, behindNow, sprites);
    if (!replay.empty() && !list.empty()) return examples(replay, list, film, vm, video, sound, raster, folder, settings, behindNow, sprites);
    if (!replay.empty() && measured) return measure(replay, from, to, vm, video, sound, raster, folder, settings, behindNow, sprites);
    if (!replay.empty()) return record(replay, film, from, to, vm, video, sound, raster, folder, settings, behindNow, sprites);

    Quit quit;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO)) throw std::runtime_error(SDL_GetError());
    std::unique_ptr<SDL_Window, void (*)(SDL_Window *)> window(
        SDL_CreateWindow("Beyond the Fissure", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 800,
                         SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                             (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0)),
        SDL_DestroyWindow);
    if (!window) throw std::runtime_error(SDL_GetError());
    Renderer renderer(window.get(), folder);
    printf("Drawing on %s. %d photographs of places, %d figures. Tab opens the menu.\n", renderer.gpu().c_str(), int(photos.count()), int(sprites.count()));

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = mix;
    want.userdata = &sound;
    const SDL_AudioDeviceID audio = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);
    else fprintf(stderr, "[WARN] No sound: %s\n", SDL_GetError());
    // The mixer runs on a thread of its own and uses `sound`: it has to stop first, however we leave
    struct Silence { SDL_AudioDeviceID id; ~Silence() { if (id) SDL_CloseAudioDevice(id); } } silence{audio};

    vm.setupPart(part);
    Overlay overlay;
    overlay.say("Tab: how real it looks");
    std::vector<uint8_t> last;          // what is on the screen
    uint32_t lastPalette[16] = {};
    std::vector<PhotoLayer> lastBehind;
    float seconds = 0, lastSeconds = -1;
    bool changed = true, running = true, unsaved = false;
    using Clock = std::chrono::steady_clock;
    const auto tick = std::chrono::milliseconds(20);
    auto next = Clock::now();

    while (running && !vm.isHalted()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            if (ev.type == SDL_WINDOWEVENT) changed = true;
            if (ev.type != SDL_KEYDOWN) continue;
            const SDL_Keycode key = ev.key.keysym.sym;
            const auto use = [&](const Settings &s) { settings = s; changed = unsaved = true; };
            Settings s = settings;
            if (overlay.open) {
                const int by = key == SDLK_RIGHT || key == SDLK_d || key == SDLK_RETURN ? 1 : key == SDLK_LEFT || key == SDLK_a ? -1 : 0;
                const int lines = NUM_SETTINGS + 1;
                if (key == SDLK_UP || key == SDLK_w) overlay.line = (overlay.line + lines - 1) % lines;
                if (key == SDLK_DOWN || key == SDLK_s) overlay.line = (overlay.line + 1) % lines;
                if (by && overlay.line == 0) applyPreset(s, nextPreset(s, by));
                if (by && overlay.line) stepSetting(s, SETTINGS[overlay.line - 1], by);
                if (by) use(s);
                changed = true;
            }
            if (ev.key.repeat) continue;
            if (key == SDLK_TAB || (key == SDLK_ESCAPE && overlay.open)) {
                overlay.open = !overlay.open;
                overlay.messageUntil = 0;
                changed = true;
                if (!overlay.open && unsaved) {
                    unsaved = !saveSettings(settings, config);
                    if (unsaved) overlay.say("Could not save the settings");
                }
            } else if (key == SDLK_ESCAPE) {
                running = false;
            } else if (key == SDLK_F1) {
                s.neural = 1 - s.neural;
                use(s);
                overlay.say(s.neural > 0 ? "Neural rendering on" : "Neural rendering off");
            } else if (key == SDLK_F2) {
                applyPreset(s, nextPreset(s, 1));
                use(s);
                overlay.say(std::string("Amount: ") + presetName(s));
            } else if (key == SDLK_F3) {
                s.compare = 1 - s.compare;
                use(s);
            } else if (key == SDLK_F11 || (key == SDLK_f && !overlay.open)) {
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(window.get(), fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            } else if (key == SDLK_r && !overlay.open) {
                if (audio) SDL_LockAudioDevice(audio);
                vm.setupPart(part);
                if (audio) SDL_UnlockAudioDevice(audio);
            }
        }

        // The game goes at 50 ticks a second whatever a picture costs; after a long pause it does not catch up.
        const auto now = Clock::now();
        if (now - next > tick * 5) next = now;
        while (next <= now) {
            next += tick;
            if (overlay.open) continue;      // it waits while the menu is open
            const Uint8 *k = SDL_GetKeyboardState(nullptr);
            const bool left = k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A], right = k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D];
            const bool up = k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W], down = k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S];
            const bool act = k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_Z];
            vm.updateInput(int16_t(right - left), int16_t(down - up), act);
            if (audio) SDL_LockAudioDevice(audio);
            vm.runFrame();
            seconds += 0.02f;
            if (audio) SDL_UnlockAudioDevice(audio);
        }

        readPaintings();
        raster.resize(settings.columns() * int(settings.smooth), settings.rows() * int(settings.smooth));
        const size_t bytes = size_t(raster.width()) * raster.height();
        readPalette(video, palette);
        changed |= overlay.expire();
        const auto behind = behindNow();
        // Water goes on moving when nothing else does
        for (const PhotoLayer &l : behind) changed |= settings.photo && settings.motion > 0 && l.photo->moves && seconds != lastSeconds;
        changed |= behind.size() != lastBehind.size();
        for (size_t i = 0; !changed && i < behind.size(); ++i)
            changed = behind[i].photo != lastBehind[i].photo || behind[i].dy != lastBehind[i].dy;
        lastBehind = behind;
        if (changed || last.size() != bytes || memcmp(last.data(), raster.shown(), bytes) || memcmp(palette, lastPalette, sizeof palette)) {
            if (renderer.mustLoad(settings)) {
                // Loading takes seconds: say so on the picture without the network first
                Settings plain = settings;
                plain.neural = 0;
                Overlay note;
                note.say("Loading the DLSS 5 network...");
                renderer.draw(plain, raster.shown(), palette, note.draw(plain, renderer), behind, seconds, &sprites, raster.owners(), &raster.numbers());
                renderer.present();
            }
            renderer.draw(settings, raster.shown(), palette, overlay.draw(settings, renderer), behind, seconds, &sprites, raster.owners(), &raster.numbers());
            // The menu tells how the network fared, which is known only now
            if (overlay.open) renderer.draw(settings, raster.shown(), palette, overlay.draw(settings, renderer), behind, seconds, &sprites, raster.owners(), &raster.numbers());
            renderer.present();
            last.assign(raster.shown(), raster.shown() + bytes);
            memcpy(lastPalette, palette, sizeof palette);
            lastSeconds = seconds;
            changed = false;
        }
        const auto left = next - Clock::now();
        if (left > Clock::duration::zero()) SDL_Delay(uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(left).count()));
    }
    if (unsaved && !saveSettings(settings, config)) fprintf(stderr, "[WARN] Could not write %s\n", config.c_str());
    return 0;
}
}

int main(int argc, char **argv) {
    try {
        return play(argc, argv);
    } catch (const std::exception &e) {
        fprintf(stderr, "Beyond the Fissure: %s\n", e.what());
        return 1;
    }
}
