#pragma once

#include <vector>

#include "components/elementx/ExUi.h"

class GfxRenderer;

// ElementX pull-down quick bar (top-anchored card with the light sliders and the quick-setting buttons).
// Pure drawing + hit-testing over a plain data model, so the host preview renders the very same code.
namespace qb {

enum class Act : uint8_t { None, Panel, Brightness, Warmth, LightToggle, Night, Refresh, Rotate, Touch, Ble, Lock };

struct Hit {
  ex::Box box{0, 0, 0, 0};
  Act act = Act::None;
  int pad = 0;  // sliders: thumb radius (track runs box.x+pad .. box.x+box.w-pad)
};

struct Data {
  int brightness = 60, warmth = 50;  // 0..100
  bool lightOn = true, hasLight = true, hasWarmth = true, lightToggle = true;
  bool night = false, touchOn = true, ble = false, bleAvail = true;
  bool rotating = false;  // Girar was tapped: its button stays inked until the reader shows the turned page
  int orientation = 0;  // 0..3
};

class Bar {
 public:
  void draw(const GfxRenderer& r, const Data& d);
  Hit hit(int x, int y) const;
  ex::Box panel() const { return panel_; }
  static int permille(const Hit& h, int x);

 private:
  std::vector<Hit> hits_;
  ex::Box panel_{0, 0, 0, 0};
  void add(ex::Box b, Act a, int pad = 0) { hits_.push_back({b, a, pad}); }
};

}  // namespace qb
