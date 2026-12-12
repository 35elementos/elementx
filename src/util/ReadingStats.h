#pragma once

#include <cstdint>

#include "ReadingStatsCore.h"

// Reading statistics on the device: counts kept in RAM, written to the SD card only on flush() (leaving a book,
// going to sleep), never on every page.
namespace readingstats {

int32_t today();  // local day number, kNoDay when the clock is not set
const Data& data();

// Reader hooks.
void beginSession(uint32_t nowMs);
void notePage(const char* bookPath, const char* title, bool forward, uint32_t nowMs);
void noteFinished(const char* bookPath, const char* title);
void endSession(const char* bookPath, const char* title, uint32_t nowMs);  // adds the last gap and saves

}  // namespace readingstats
