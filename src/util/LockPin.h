#pragma once
#include <cstdint>

// Optional lock-screen PIN. A casual-access lock, not real security: the hash
// lives in the settings file on a readable SD card. Every failure path fails
// OPEN so a corrupt or missing hash can never lock the owner out.
namespace lockpin {

constexpr const char* RESET_FILE = "/elementx-reset-pin.txt";

// True only when the lock is enabled AND a well-formed salt/hash is stored.
// An enabled flag with a bad hash is logged and treated as disabled.
bool isActive();

// Store a new salted hash for a 4-digit PIN (digits '0'..'9') and enable the lock.
bool setPin(const char* pin4);

// Constant-time-ish compare of a candidate against the stored hash.
bool verify(const char* pin4);

// Disable the lock and clear the stored hash/salt (does not save).
void clear();

// If the reset file exists on the SD root: disable + clear the PIN, delete the
// file, save settings. Returns true when a reset happened. Needs Storage and
// SETTINGS loaded.
bool consumeResetFile();

}  // namespace lockpin
