#pragma once

#include <cstdint>
#include <string>

#include "ExFonts.h"
#include "ExIcons.h"

class GfxRenderer;

// ElementX shared drawing helpers. All geometry is the prototype's CSS px (454x774 screen) mapped
// onto the 480x800 panel; e-ink adaptation per docs/design/GLOBAL.md (flat white surfaces, gray
// dither outlines, solid black for active state, no shadows/gradients).
namespace ex {

// CSS px -> device px. X/Y map positions per axis (480/454, 800/774); S maps sizes uniformly.
int X(float css);
int Y(float css);
int S(float css);

// ElementX scale (B12): text 14 / 17 / 20 / 28, icons 20 / 24 / 32 (28 only for the dock), spacing in multiples of 8
// (4 for hairline tweaks), touch targets >= 52 (aim 56). New code uses these; older screens are being swept over.
constexpr int kTextS = 14, kTextM = 17, kTextL = 20, kTextXL = 28;
constexpr int kIconS = 20, kIconM = 24, kIconL = 32;
constexpr int kSp1 = 8, kSp2 = 16, kSp3 = 24, kSp4 = 32;
constexpr int kTouchMin = 52, kTouchGoal = 56;

struct Box {
  int x, y, w, h;
  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// UI text in the active language: pt for Portuguese (PT/P2), en for every other language.
const char* T(const char* pt, const char* en);

// Pixel height of a face (cap-height centering).
int fontPx(int fontId);

enum class Align : uint8_t { Left, Center, Right };
// Text with the cap-height centre on cy.
void textCY(const GfxRenderer& r, int fontId, int x, int cy, const char* text, Align a = Align::Left,
            bool black = true);
// Text with its baseline on `baseline`.
void textBL(const GfxRenderer& r, int fontId, int x, int baseline, const char* text, Align a = Align::Left,
            bool black = true);
// Ellipsised copy of text that fits maxW.
std::string fit(const GfxRenderer& r, int fontId, const char* text, int maxW);

// Icon bitmap (nearest available size <= size) with its top-left at x,y; ink=false draws white.
void icon(const GfxRenderer& r, Ic id, int size, int x, int y, bool ink = true);
void iconCenter(const GfxRenderer& r, Ic id, int size, int cx, int cy, bool ink = true);

// Shapes (gray dither outlines; White/Black fills).
void disc(const GfxRenderer& r, int cx, int cy, int d, bool black);
void roundBox(const GfxRenderer& r, Box b, int rad, bool fillWhite, int borderPx, int borderGray /*0 none,1 light,2 dark,3 black*/);
// Flat card: white fill, dark-gray 1px border, light-gray 2px drop edge underneath. focus -> 2px black ring.
// floating=true (dock, continue card, sheets/popups): solid hard shadow, +1 px right / +3 px down.
void card(const GfxRenderer& r, Box b, int rad = 22, bool focus = false, bool floating = false);
void hardShadow(const GfxRenderer& r, Box b, int rad);
// Selectable tile (tool tile, cell): active = solid black.
void tile(const GfxRenderer& r, Box b, int rad, bool active, bool focus = false);
// Round icon button/badge: d diameter; active = black fill with white icon.
void iconCircle(const GfxRenderer& r, int cx, int cy, int d, Ic id, int iconSize, bool active, bool focus = false);
// Slim pill progress bar (track light gray, fill black).
void progress(const GfxRenderer& r, Box b, int percent);

// Status bar: time left, Wi-Fi + battery glyph + % right (y 0-36).
void statusBar(const GfxRenderer& r);
// Radio icon state (Wi-Fi / Bluetooth) and a signature that changes whenever either icon changes.
int radioIconSignature();
// The manager names the foreground activity; statusBar() remembers who drew it so a state change repaints only
// screens that actually show the bar.
void setStatusBarContext(const void* activity);
bool statusBarShownBy(const void* activity);

// Floating dock.
enum Dock : int { DOCK_HOME = 0, DOCK_LIBRARY, DOCK_READING, DOCK_TOOLS, DOCK_SETTINGS, DOCK_COUNT };
Box dockBox();
Box dockButton(int index);  // touch/visual box of one round button
void dock(const GfxRenderer& r, int active, int focus = -1);

// List row: icon circle + title + subtitle + chevron.
void listRow(const GfxRenderer& r, Box b, Ic id, const char* title, const char* subtitle, bool focus = false);

}  // namespace ex
