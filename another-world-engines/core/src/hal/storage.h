#pragma once

#include "types.h"
#include "hw_config.h"


class Storage {
public:
    static bool init();
    static bool readFile(const char *path, uint8_t *buffer, size_t size);
    static bool readBankChunk(const char *bankName, uint32_t offset, uint8_t *buffer, size_t size);
    static bool unpackBankChunk(const char *bankName, uint32_t offset, uint8_t *dst, uint32_t unpackedSize);
    static bool exists(const char *path);
};

