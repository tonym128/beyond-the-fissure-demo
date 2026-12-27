#pragma once

#include <stddef.h>
#include <stdint.h>

// The game data compiled into the executable; written by tools/embed_data.py.
struct EmbeddedFile {
    const char *name;
    const uint8_t *bytes;
    size_t size;
};

extern const EmbeddedFile kEmbeddedFiles[];
extern const size_t kEmbeddedFileCount;
