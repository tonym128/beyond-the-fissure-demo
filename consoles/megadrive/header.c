#include <genesis.h>

__attribute__((externally_visible))
const ROMHeader rom_header = {
    "SEGA MEGA DRIVE ",
    "(C)TONY 2026.DEC",
    "BEYOND THE FISSURE                              ",
    "BEYOND THE FISSURE                              ",
    "GM 00000000-01",
    0x000,
    "J               ",
    0x00000000,
    0x003FFFFF, // build.sh puts in the size and the checksum
    0xE0FF0000,
    0xE0FFFFFF,
    "  ",
    0x2020,
    0x20202020,
    0x20202020,
    "            ",
    "                                        ",
    "JUE             "
};
