# Host screen preview

Renders the firmware's real UI drawing code (GfxRenderer, fonts, UITheme, CoverGridHomeUi,
FreeInkUI, extracted activity render methods) on Linux to 480x800 PNGs (X4 Pro, portrait).

    tools/preview/render_all.sh [--lang en] [--clock-format 1]
    build/preview/preview <desktop|library|settings|reader-menu> [--lang pt|en] [--clock-style 0-6] [--theme N] -o out.png

Hardware (display, RTC, battery, Wi-Fi, SD, input) is stubbed in `host_impl.cpp` / `stubs/`;
time is fixed at Thu 10 Dec 2026 06:54, battery 99%, Wi-Fi connected, fake SD in build/preview/fakesd.
Activity screens are compiled from the unmodified firmware sources by `extract_methods.py`.
Output is 1-bit (grays are the firmware's dither patterns); no grayscale-plane overlays.
