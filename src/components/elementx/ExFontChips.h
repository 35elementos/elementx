#pragma once

#include <cstdint>
#include <cstring>

namespace ex {

// Baked 1-bit "Aa" specimen of one reading family (see tools/gen_font_chips.py).
struct ChipSpecimen {
  const char* family;
  uint8_t w, h;
  const uint8_t* bits;  // row-major, MSB first, rows padded to whole bytes
};

// nullptr for a family that was not baked (the chip then falls back to the family's initials).
const ChipSpecimen* chipSpecimen(const char* family);

}  // namespace ex
