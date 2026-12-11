#pragma once
#include <cstdint>

// size: 16x14
// ElementX "touch disabled" status icon: a tap circle crossed by a diagonal
// slash, drawn next to the battery in the reader footer while reader touch
// is off. Same 1-bit MSB-first layout as BookmarkStatusIcon.
static const uint8_t TouchOffStatusIcon[] = {0x00, 0x03, 0x07, 0xC6, 0x08, 0x2C, 0x10, 0x18, 0x10, 0x30,
                                             0x10, 0x60, 0x10, 0xC0, 0x11, 0x80, 0x13, 0x00, 0x0E, 0x00,
                                             0x0F, 0xC0, 0x18, 0x00, 0x30, 0x00, 0x60, 0x00};
