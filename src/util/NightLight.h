#pragma once

// Luz noturna: while the clock is inside the configured window the frontlight warmth goes to the chosen level; outside
// it returns to the user's normal warmth. Needs a trustworthy wall clock (battery-backed RTC or an NTP sync).
namespace nightlight {

// True when the clock holds a plausible date (RTC present and set, or synced).
bool timeReady();

// True while the window is applied.
bool active();

// Pure window test on whole hours (from == until means never). Exposed for tests.
bool inWindow(int hour, int from, int until);

// Checks the clock once per minute (force = now). Call from the main loop.
void tick(bool force = false);

}  // namespace nightlight
