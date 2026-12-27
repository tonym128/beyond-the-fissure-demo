#include "storage.h"
#include <stdio.h>
#include <string.h>

#if defined(ARDUINO)
#include <SPIFFS.h>
#else

// Where the game data comes from on a computer. The builds we hand to friends
// carry it inside the executable (BTF_EMBED_DATA, see tools/embed_data.py), so
// there is no data/ folder to lose; everything else reads it from disk.
#if defined(BTF_EMBED_DATA)

#include "embedded_data.h"

struct DataFile {
    const uint8_t *bytes;
    size_t size;
    size_t pos;
    bool open;

    explicit DataFile(const char *path) : bytes(nullptr), size(0), pos(0), open(false) {
        if (path[0] == '/') ++path;
        for (size_t i = 0; i < kEmbeddedFileCount; ++i) {
            if (strcmp(kEmbeddedFiles[i].name, path) == 0) {
                bytes = kEmbeddedFiles[i].bytes;
                size = kEmbeddedFiles[i].size;
                open = true;
                return;
            }
        }
    }
    void seek(size_t offset) { pos = offset < size ? offset : size; }
    size_t read(uint8_t *buffer, size_t count) {
        if (count > size - pos) count = size - pos;
        memcpy(buffer, bytes + pos, count);
        pos += count;
        return count;
    }
};

#else

struct DataFile {
    FILE *f;
    bool open;

    explicit DataFile(const char *path) : f(fopen(path, "rb")), open(false) {
        if (!f) {
            char localPath[128];
            snprintf(localPath, sizeof(localPath), "data/%s", path);
            f = fopen(localPath, "rb");
        }
        open = f != nullptr;
    }
    ~DataFile() { if (f) fclose(f); }
    void seek(size_t offset) { fseek(f, (long)offset, SEEK_SET); }
    size_t read(uint8_t *buffer, size_t count) { return fread(buffer, 1, count, f); }

private:
    DataFile(const DataFile &);
    DataFile &operator=(const DataFile &);
};

#endif
#endif

bool Storage::init() {
#if defined(ARDUINO)
    if (!SPIFFS.begin(false)) {
        printf("Storage::init SPIFFS Mount Failed (trying fallback)...\n");
        if (!SPIFFS.begin(false, "/spiffs", 10, "spiffs")) {
            printf("Storage::init SPIFFS Mount Failed completely\n");
            return false;
        }
    }
    printf("Storage::init SPIFFS Mounted Successfully\n");
    File root = SPIFFS.open("/");
    File file = root.openNextFile();
    while (file) {
        printf("  [SPIFFS] %s (%u bytes)\n", file.name(), file.size());
        file = root.openNextFile();
    }
    return true;
#else
    return true;
#endif
}

bool Storage::exists(const char *path) {
    char fullPath[64];
    if (path[0] == '/') {
        snprintf(fullPath, sizeof(fullPath), "%s", path);
    } else {
        snprintf(fullPath, sizeof(fullPath), "/%s", path);
    }
#if defined(ARDUINO)
    return SPIFFS.exists(fullPath);
#else
    DataFile f(path);
    return f.open;
#endif

}

bool Storage::readFile(const char *path, uint8_t *buffer, size_t size) {
    if (!buffer || size == 0) return false;

    char fullPath[64];
    if (path[0] == '/') {
        snprintf(fullPath, sizeof(fullPath), "%s", path);
    } else {
        snprintf(fullPath, sizeof(fullPath), "/%s", path);
    }

#if defined(ARDUINO)
    File f = SPIFFS.open(fullPath, "r");
    if (!f) {
        printf("Storage::readFile Failed to open %s\n", fullPath);
        return false;
    }
    size_t bytesRead = f.read(buffer, size);
    f.close();
    return bytesRead > 0;
#else
    DataFile f(path);
    if (!f.open) return false;
    size_t bytesRead = f.read(buffer, size);
    return bytesRead > 0;
#endif
}

bool Storage::readBankChunk(const char *bankName, uint32_t offset, uint8_t *buffer, size_t size) {
    if (!buffer || size == 0) return false;

    char fullPath[64];
    if (bankName[0] == '/') {
        snprintf(fullPath, sizeof(fullPath), "%s", bankName);
    } else {
        snprintf(fullPath, sizeof(fullPath), "/%s", bankName);
    }

#if defined(ARDUINO)
    File f = SPIFFS.open(fullPath, "r");
    if (!f) {
        printf("Storage::readBankChunk Failed to open %s\n", fullPath);
        return false;
    }
    f.seek(offset);
    size_t bytesRead = f.read(buffer, size);
    f.close();
    return bytesRead == size;
#else
    DataFile f(bankName);
    if (!f.open) return false;
    f.seek(offset);
    size_t bytesRead = f.read(buffer, size);
    return bytesRead == size;
#endif
}

bool Storage::unpackBankChunk(const char *bankName, uint32_t offset, uint8_t *dst, uint32_t unpackedSize) {

    if (!dst || unpackedSize == 0) return false;
    char fullPath[64];
    if (bankName[0] == '/') {
        snprintf(fullPath, sizeof(fullPath), "%s", bankName);
    } else {
        snprintf(fullPath, sizeof(fullPath), "/%s", bankName);
    }

#if defined(ARDUINO)
    File f = SPIFFS.open(fullPath, "r");
    if (!f) return false;
    f.seek(offset);
#else
    DataFile f(bankName);
    if (!f.open) return false;
    f.seek(offset);
#endif

    uint8_t fileChunk[512];
    int chunkPos = 0;
    int chunkLen = 0;

    auto readNextByte = [&]() -> uint8_t {
        if (chunkPos >= chunkLen) {
#if defined(ARDUINO)
            chunkLen = f.read(fileChunk, sizeof(fileChunk));
#else
            chunkLen = (int)f.read(fileChunk, sizeof(fileChunk));
#endif
            chunkPos = 0;
            if (chunkLen <= 0) return 0;
        }
        return fileChunk[chunkPos++];
    };

    uint32_t dstPos = 0;
    uint32_t bitBuffer = 0;
    int bitCount = 0;

    auto getBit = [&]() -> uint32_t {
        if (bitCount == 0) {
            bitBuffer = ((uint32_t)readNextByte() << 24) |
                        ((uint32_t)readNextByte() << 16) |
                        ((uint32_t)readNextByte() << 8) |
                        (uint32_t)readNextByte();
            bitCount = 32;
        }
        uint32_t bit = (bitBuffer >> 31) & 1;
        bitBuffer <<= 1;
        bitCount--;
        return bit;
    };

    auto getBits = [&](int count) -> uint32_t {
        uint32_t val = 0;
        for (int i = 0; i < count; i++) {
            val = (val << 1) | getBit();
        }
        return val;
    };

    while (dstPos < unpackedSize) {
        if (getBit() == 0) {
            dst[dstPos++] = (uint8_t)getBits(8);
        } else {
            uint32_t count = 0;
            uint32_t winOffset = 0;

            if (getBit() == 0) {
                count = 2;
                winOffset = getBits(8);
            } else {
                uint32_t mode = getBits(2);
                if (mode == 0) {
                    count = 3;
                    winOffset = getBits(9);
                } else if (mode == 1) {
                    count = 4;
                    winOffset = getBits(10);
                } else if (mode == 2) {
                    count = (uint32_t)getBits(8) + 1;
                    winOffset = getBits(12);
                } else {
                    count = (uint32_t)getBits(8) + 1;
                    winOffset = getBits(16);
                }
            }

            for (uint32_t k = 0; k < count && dstPos < unpackedSize; k++) {
                if (winOffset <= dstPos) {
                    dst[dstPos] = dst[dstPos - winOffset];
                } else {
                    dst[dstPos] = 0;
                }
                dstPos++;
            }
        }
    }

#if defined(ARDUINO)
    f.close();
#endif
    return true;
}


