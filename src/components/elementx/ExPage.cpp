#include "ExPage.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

namespace ex {
namespace {
constexpr int kX = 22, kW = 436;  // card column
constexpr int kGap = 16;
constexpr int kSwitchW = 54, kSwitchH = 30;
constexpr int kPillH = 34;

// Select label currently shown in the pill.
std::string selLabel(const Row& r) {
  if (r.value) return r.value();
  const int i = r.index ? r.index() : 0;
  return i >= 0 && i < static_cast<int>(r.options.size()) ? r.options[i] : std::string();
}

int pillWidth(const GfxRenderer& g, const Row& r) {
  const std::string s = selLabel(r);
  return std::min(150, g.getTextWidth(F_13_SB, s.c_str()) + 42);
}

constexpr int kSoonW = 68;

int controlWidth(const GfxRenderer& g, const Row& r, bool inset) {
  if (r.soon) return kSoonW + 12;
  switch (r.kind) {
    case Row::Switch: return kSwitchW + 14;
    case Row::Select: return pillWidth(g, r) + 12;
    case Row::Radio: return 40;
    case Row::Nav: return (inset ? 52 : 34) + (r.value ? g.getTextWidth(F_13_SB, r.value().c_str()) + 8 : 0);
    case Row::Info: return r.value ? g.getTextWidth(F_13_SB, r.value().c_str()) + 20 : 0;
    default: return 0;
  }
}

int textLeft(const Row& r, bool inset) {
  if (!r.avatar.empty() || r.icon != Ic::Count) return 71;
  return inset ? 26 : 15;
}

void chevronDown(const GfxRenderer& g, int cx, int cy) {
  g.drawLine(cx - 5, cy - 2, cx, cy + 3, 2, true);
  g.drawLine(cx, cy + 3, cx + 5, cy - 2, 2, true);
}
}  // namespace

std::vector<std::string> wrapLines(const GfxRenderer& r, int fontId, const std::string& text, int maxW) {
  std::vector<std::string> out;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    const std::string para = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    std::string line, word;
    auto flushWord = [&] {
      if (word.empty()) return;
      const std::string cand = line.empty() ? word : line + " " + word;
      if (!line.empty() && r.getTextWidth(fontId, cand.c_str()) > maxW) {
        out.push_back(line);
        line = word;
      } else {
        line = cand;
      }
      word.clear();
    };
    for (char c : para) {
      if (c == ' ') flushWord();
      else word += c;
    }
    flushWord();
    out.push_back(line);
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  return out;
}

int Page::maxScroll() const { return std::max(0, total_ - 800); }

void Page::scrollBy(int dy) { scroll = std::clamp(scroll + dy, 0, maxScroll()); }

void Page::layout(const GfxRenderer& g) {
  targets_.clear();
  lay_.assign(blocks.size(), BlockLay{});
  int y;
  if (root) {
    y = 126;
  } else {
    targets_.push_back({Target::Back, -1, -1, Box{41 - 21, 77 - 21, 42, 42}});
    y = 113;
  }
  bool afterSec = false;
  for (size_t bi = 0; bi < blocks.size(); ++bi) {
    Block& b = blocks[bi];
    BlockLay& L = lay_[bi];
    if (bi > 0 && !afterSec) y += kGap;
    afterSec = false;
    L.y = y;
    switch (b.kind) {
      case Block::Sec:
        y += 22;
        afterSec = true;
        y += 6;
        L.h = 22;
        continue;
      case Block::Note: {
        const auto lines = wrapLines(g, F_12_MD, b.text, kW - 8);
        L.h = static_cast<int>(lines.size()) * 17 + 2;
        break;
      }
      case Block::Seg: {
        L.h = 44;
        targets_.push_back({Target::SegT, static_cast<int>(bi), 0, Box{kX, y, kW, 44}});
        break;
      }
      case Block::Buttons: {
        L.h = 46;
        const int n = static_cast<int>(b.btns.size());
        const int bw = (kW - (n - 1) * 10) / std::max(1, n);
        for (int i = 0; i < n; ++i)
          if (!b.btns[i].soon) targets_.push_back({Target::BtnT, static_cast<int>(bi), i, Box{kX + i * (bw + 10), y, bw, 46}});
        break;
      }
      case Block::Card: {
        int cy = b.pad;
        const bool inset = b.pad > 0;
        for (size_t ri = 0; ri < b.rows.size(); ++ri) {
          const Row& r = b.rows[ri];
          int h;
          const int lead = textLeft(r, inset);
          const int textW = kW - lead - controlWidth(g, r, inset) - 6;
          const int dl = r.desc.empty() ? 0 : static_cast<int>(wrapLines(g, F_12_MD, r.desc, textW).size());
          if (r.kind == Row::Slider) h = 70 + (dl ? 16 * dl : 0);
          else if (!r.avatar.empty() || r.icon != Ic::Count) h = std::max(67, 51 + 16 * dl);
          else if (inset) h = dl ? 44 + 16 * dl : 54;
          else if (r.kind == Row::Radio) h = 48 + 16 * dl + (dl ? 4 : 0);
          else h = dl ? 47 + 16 * dl : 54;
          L.rowY.push_back(cy);
          L.rowH.push_back(h);
          if (!r.soon && r.kind != Row::Info)
            targets_.push_back({Target::RowT, static_cast<int>(bi), static_cast<int>(ri), Box{kX, y + cy, kW, h}});
          cy += h;
        }
        L.h = cy + b.pad;
        break;
      }
      case Block::Tiles: {
        // Two columns; a row is as tall as its tallest tile. Wide tiles span both columns.
        const int colW = 212;
        const int colX[2] = {kX, kX + kW - colW};
        int ty = y;
        size_t i = 0;
        L.rowY.assign(b.tiles.size(), 0);
        L.rowH.assign(b.tiles.size(), 0);
        if (!b.tiles.empty() && b.tiles[0].photo) {
          // Album grid: 3 portrait cells per row (3:5 picture, label underneath).
          const int cw = (kW - 20) / 3, ph = (cw - 16) * 5 / 3, h = 8 + ph + 8 + 18 + 4;
          for (size_t k = 0; k < b.tiles.size(); ++k) {
            const int c = static_cast<int>(k % 3), rr = static_cast<int>(k / 3);
            L.rowY[k] = rr * (h + 10);
            L.rowH[k] = h;
            targets_.push_back({Target::TileT, static_cast<int>(bi), static_cast<int>(k), Box{kX + c * (cw + 10), y + rr * (h + 10), cw, h}});
          }
          L.h = static_cast<int>((b.tiles.size() + 2) / 3) * (h + 10) - 10;
          break;
        }
        auto tileH = [&](const Tile& t) {
          if (t.photo) return 154;
          const int tl = static_cast<int>(wrapLines(g, F_14_SB, t.title, colW - 36).size());
          const int sl = static_cast<int>(wrapLines(g, F_12_MD, t.sub, colW - 28).size());
          return 15 + 42 + 9 + tl * 17 + 4 + sl * 16 + 13;
        };
        while (i < b.tiles.size()) {
          const Tile& t = b.tiles[i];
          if (t.wide) {
            const int sl = static_cast<int>(wrapLines(g, F_12_MD, t.sub, kW - 100).size());
            const int h = std::max(64, 30 + 17 + 4 + sl * 16 + 14);
            L.rowY[i] = ty - y;
            L.rowH[i] = h;
            targets_.push_back({Target::TileT, static_cast<int>(bi), static_cast<int>(i), Box{kX, ty, kW, h}});
            ty += h + 13;
            ++i;
            continue;
          }
          int h = tileH(t);
          const bool pair = i + 1 < b.tiles.size() && !b.tiles[i + 1].wide;
          if (pair) h = std::max(h, tileH(b.tiles[i + 1]));
          for (int c = 0; c < (pair ? 2 : 1); ++c) {
            L.rowY[i + c] = ty - y;
            L.rowH[i + c] = h;
            targets_.push_back({Target::TileT, static_cast<int>(bi), static_cast<int>(i + c), Box{colX[c], ty, colW, h}});
          }
          ty += h + 13;
          i += pair ? 2 : 1;
        }
        L.h = ty - 13 - y;
        break;
      }
      case Block::Empty: {
        const auto lines = wrapLines(g, F_12_MD, b.text, kW - 60);
        L.h = 28 + 52 + 16 + 20 + 8 + static_cast<int>(lines.size()) * 17 + 28;
        break;
      }
      case Block::Custom: L.h = b.customH; break;
    }
    y += L.h;
  }
  total_ = y + bottomPad;
  scroll = std::clamp(scroll, 0, maxScroll());
}

void Page::reveal(int t) {
  if (t < 0 || t >= targetCount()) return;
  const Box b = targets_[t].box;
  if (targets_[t].kind == Target::Back) {
    scroll = 0;
    return;
  }
  const int top = 46, bottom = dockBox().y - 8;
  if (b.y + b.h - scroll > bottom) scroll = b.y + b.h - bottom;
  if (b.y - scroll < top) scroll = b.y - top;
  scroll = std::clamp(scroll, 0, maxScroll());
}

bool Page::isBack(int t) const { return t >= 0 && t < targetCount() && targets_[t].kind == Target::Back; }

bool Page::isSlider(int t) const {
  if (t < 0 || t >= targetCount() || targets_[t].kind != Target::RowT) return false;
  return rowAt(targets_[t].block, targets_[t].row).kind == Row::Slider;
}

int Page::hit(int x, int y) const {
  const int cy = y + scroll;
  for (int i = 0; i < targetCount(); ++i) {
    Box b = targets_[i].box;
    if (targets_[i].kind == Target::Back) {
      if (x >= b.x - 6 && x < b.x + b.w + 12 && y >= b.y - 6 && y < b.y + b.h + 8) return i;
      continue;
    }
    if (b.contains(x, cy)) return i;
  }
  return -1;
}

bool Page::dragSlider(int t, int x) {
  if (!isSlider(t)) return false;
  const Target& tg = targets_[t];
  const Row& r = rowAt(tg.block, tg.row);
  if (r.soon || !r.set) return false;
  const int x0 = tg.box.x + 15 + 13, x1 = tg.box.x + tg.box.w - 15 - 13;
  const float f = std::clamp(static_cast<float>(x - x0) / static_cast<float>(x1 - x0), 0.0f, 1.0f);
  int v = r.min + static_cast<int>(f * static_cast<float>(r.max - r.min) + 0.5f);
  v = r.min + ((v - r.min + r.step / 2) / r.step) * r.step;
  v = std::clamp(v, r.min, r.max);
  if (r.get && r.get() == v) return false;
  r.set(v);
  return true;
}

bool Page::adjust(int t, int dir) {
  if (t < 0 || t >= targetCount()) return false;
  const Target& tg = targets_[t];
  if (tg.kind == Target::SegT) {
    Block& b = blocks[tg.block];
    const int n = static_cast<int>(b.options.size());
    const int cur = b.index ? b.index() : 0;
    const int nx = std::clamp(cur + dir, 0, n - 1);
    if (nx != cur && b.choose) {
      b.choose(nx);
      return true;
    }
    return false;
  }
  if (tg.kind != Target::RowT) return false;
  Row& r = rowAt(tg.block, tg.row);
  if (r.kind == Row::Slider && r.set && r.get) {
    const int v = std::clamp(r.get() + dir * r.step, r.min, r.max);
    if (v == r.get()) return false;
    r.set(v);
    return true;
  }
  if (r.kind == Row::Select && r.choose && !r.options.empty()) {
    const int n = static_cast<int>(r.options.size());
    r.choose(((r.index ? r.index() : 0) + dir + n) % n);
    return true;
  }
  return false;
}

bool Page::activate(int t, int x) {
  if (t < 0 || t >= targetCount()) return true;
  const Target tg = targets_[t];
  switch (tg.kind) {
    case Target::Back: return false;
    case Target::SegT: {
      Block& b = blocks[tg.block];
      const int n = static_cast<int>(b.options.size());
      int idx = x >= 0 ? (x - tg.box.x) * n / tg.box.w : ((b.index ? b.index() : 0) + 1) % n;
      idx = std::clamp(idx, 0, n - 1);
      if (b.choose) b.choose(idx);
      return true;
    }
    case Target::BtnT: {
      const Btn& bt = blocks[tg.block].btns[tg.row];
      if (bt.go) bt.go();
      return true;
    }
    case Target::TileT: {
      const Tile& tl = blocks[tg.block].tiles[tg.row];
      if (tl.go) tl.go();
      return true;
    }
    case Target::RowT: {
      Row& r = rowAt(tg.block, tg.row);
      switch (r.kind) {
        case Row::Switch:
          if (r.setOn) r.setOn(!(r.on && r.on()));
          break;
        case Row::Select:
          if (r.options.empty()) break;
          popup_ = {true, tg.block, tg.row, r.index ? r.index() : 0};
          break;
        case Row::Slider:
          if (x >= 0) dragSlider(t, x);
          break;
        case Row::Nav:
        case Row::Radio:
          if (r.go) r.go();
          break;
        default: break;
      }
      return true;
    }
  }
  return true;
}

void Page::popupMove(int dir) {
  if (!popup_.open) return;
  const int n = static_cast<int>(rowAt(popup_.block, popup_.row).options.size());
  popup_.sel = std::clamp(popup_.sel + dir, 0, n - 1);
}

void Page::applyPopupChoice() {
  Row& r = rowAt(popup_.block, popup_.row);
  if (r.choose) r.choose(popup_.sel);
  popup_.open = false;
}

bool Page::popupConfirm() {
  if (!popup_.open) return false;
  applyPopupChoice();
  return true;
}

bool Page::popupTap(int x, int y) {
  if (!popup_.open) return false;
  for (size_t i = 0; i < popupBoxes_.size(); ++i) {
    if (popupBoxes_[i].contains(x, y)) {
      popup_.sel = static_cast<int>(i);
      applyPopupChoice();
      return true;
    }
  }
  popup_.open = false;
  return true;
}

void Page::drawSwitch(const GfxRenderer& r, int cx, int cy, bool on) const {
  const Box b{cx - kSwitchW / 2, cy - kSwitchH / 2, kSwitchW, kSwitchH};
  if (on) {
    r.fillRoundedRect(b.x, b.y, b.w, b.h, 15, Color::Black);
    disc(r, cx + 12, cy, 22, false);
  } else {
    roundBox(r, b, 15, true, 1, 3);
    disc(r, cx - 12, cy, 22, true);
    disc(r, cx - 12, cy, 20, false);
  }
}

void Page::draw(const GfxRenderer& r, int focus) const {
  const auto oldClip = r.getClipRect();
  r.setClipRect(0, 36, 480, 764);
  const int oy = -scroll;

  // Header.
  if (root) {
    textCY(r, F_24_SB, X(20), 74 + oy, title.c_str());
    if (!subtitle.empty()) textCY(r, F_12_MD, X(20), 100 + oy, subtitle.c_str());
  } else {
    iconCircle(r, 41, 77 + oy, S(40), Ic::ChevronLeft, 20, false, focus == 0);
    textCY(r, F_20_SB, 72, 77 + oy, title.c_str());
  }

  // Which target index each row/btn/tile owns (for focus rings).
  auto targetOf = [&](Target::Kind k, int b, int rr) {
    for (int i = 0; i < targetCount(); ++i)
      if (targets_[i].kind == k && targets_[i].block == b && targets_[i].row == rr) return i;
    return -1;
  };

  for (size_t bi = 0; bi < blocks.size(); ++bi) {
    const Block& b = blocks[bi];
    const BlockLay& L = lay_[bi];
    const int by = L.y + oy;
    if (by > 800 || by + L.h < 0) continue;
    switch (b.kind) {
      case Block::Sec:
        textCY(r, F_11_B, kX + 4, by + 11, b.text.c_str());
        break;
      case Block::Note: {
        const auto lines = wrapLines(r, F_12_MD, b.text, kW - 8);
        for (size_t i = 0; i < lines.size(); ++i) textCY(r, F_12_MD, kX + 4, by + 8 + static_cast<int>(i) * 17, lines[i].c_str());
        break;
      }
      case Block::Seg: {
        const Box sb{kX, by, kW, 44};
        card(r, sb, 22, focus >= 0 && targetOf(Target::SegT, static_cast<int>(bi), 0) == focus);
        const int n = static_cast<int>(b.options.size());
        const int cur = b.index ? b.index() : 0;
        const int sw = (kW - 8) / std::max(1, n);
        for (int i = 0; i < n; ++i) {
          const Box cell{kX + 4 + i * sw, by + 4, sw, 36};
          if (i == cur) r.fillRoundedRect(cell.x, cell.y, cell.w, cell.h, 18, Color::Black);
          textCY(r, F_13_SB, cell.x + cell.w / 2, cell.y + cell.h / 2, b.options[i].c_str(), Align::Center, i != cur);
        }
        break;
      }
      case Block::Buttons: {
        const int n = static_cast<int>(b.btns.size());
        const int bw = (kW - (n - 1) * 10) / std::max(1, n);
        for (int i = 0; i < n; ++i) {
          const Btn& bt = b.btns[i];
          const Box bb{kX + i * (bw + 10), by, bw, 46};
          const bool f = !bt.soon && targetOf(Target::BtnT, static_cast<int>(bi), i) == focus && focus >= 0;
          tile(r, bb, 23, bt.primary && !bt.soon, f);
          const std::string lab = fit(r, F_14_SB, bt.label.c_str(), bw - 20);
          if (bt.soon) {
            textCY(r, F_14_SB, bb.x + bb.w / 2, bb.y + bb.h / 2 - 7, lab.c_str(), Align::Center);
            textCY(r, F_10_XB, bb.x + bb.w / 2, bb.y + bb.h / 2 + 10, "EM BREVE", Align::Center);
          } else {
            textCY(r, F_14_SB, bb.x + bb.w / 2, bb.y + bb.h / 2, lab.c_str(), Align::Center, !bt.primary);
          }
        }
        break;
      }
      case Block::Card: {
        const bool inset = b.pad > 0;
        card(r, Box{kX, by, kW, L.h}, 22, false);
        for (size_t ri = 0; ri < b.rows.size(); ++ri) {
          const Row& row = b.rows[ri];
          const int ry = by + L.rowY[ri], rh = L.rowH[ri];
          const int cy = ry + rh / 2;
          const int rx = kX, rw = kW;
          if (ri > 0) r.fillRect(rx + 15, ry, rw - 30, 1, true);
          const bool lead = !row.avatar.empty() || row.icon != Ic::Count;
          const int tx = rx + textLeft(row, inset);
          const int ctrl = controlWidth(r, row, inset);
          const int textW = rw - textLeft(row, inset) - ctrl - 6;
          const auto dlines = row.desc.empty() ? std::vector<std::string>{} : wrapLines(r, F_12_MD, row.desc, textW);
          const int right = rx + rw - 16;
          const bool hasDesc = !dlines.empty();
          int titleCY = cy;
          if (hasDesc) {
            const int blockH = 18 + static_cast<int>(dlines.size()) * 16;
            titleCY = cy - blockH / 2 + 9;
            if (row.kind == Row::Slider) titleCY = ry + 24;
            for (size_t i = 0; i < dlines.size(); ++i)
              textCY(r, F_12_MD, tx, titleCY + 18 + static_cast<int>(i) * 16, dlines[i].c_str());
          }
          if (row.kind == Row::Slider) titleCY = ry + 24;
          // Leading icon / avatar.
          if (!row.avatar.empty()) {
            disc(r, rx + 37, cy, S(40), true);
            textCY(r, F_14_SB, rx + 37, cy, row.avatar.c_str(), Align::Center, false);
          } else if (row.icon != Ic::Count) {
            iconCircle(r, rx + 37, cy, S(40), row.icon, 20, false);
          }
          (void)lead;
          const std::string titleFit = fit(r, F_14_SB, row.title.c_str(), textW);
          textCY(r, F_14_SB, tx, titleCY, titleFit.c_str());
          // Control.
          if (row.soon) {
            const Box pb{right - kSoonW, cy - 11, kSoonW, 22};
            roundBox(r, pb, 11, true, 1, 3);
            textCY(r, F_10_XB, pb.x + pb.w / 2, pb.y + pb.h / 2, "EM BREVE", Align::Center);
          } else {
            switch (row.kind) {
              case Row::Switch: drawSwitch(r, right - kSwitchW / 2, cy, row.on && row.on()); break;
              case Row::Select: {
                const int pw = pillWidth(r, row);
                const Box pb{right - pw, cy - kPillH / 2, pw, kPillH};
                roundBox(r, pb, kPillH / 2, true, 1, 3);
                const std::string s = fit(r, F_13_SB, selLabel(row).c_str(), pw - 40);
                textCY(r, F_13_SB, pb.x + 15, cy, s.c_str());
                chevronDown(r, pb.x + pb.w - 17, cy);
                break;
              }
              case Row::Radio: {
                const bool sel = row.on && row.on();
                disc(r, right - 12, cy, 24, true);
                if (sel) iconCenter(r, Ic::Check, 18, right - 12, cy, false);
                else disc(r, right - 12, cy, 22, false);
                break;
              }
              case Row::Nav: {
                const int chev = 18;
                const int ccx = inset ? rx + rw - 35 : rx + rw - 15 - chev / 2;
                iconCenter(r, row.rotateIcon ? Ic::Rotate : Ic::ChevronRight, chev, ccx, cy);
                if (row.value) textCY(r, F_13_SB, ccx - chev / 2 - 8, cy, row.value().c_str(), Align::Right);
                break;
              }
              case Row::Info:
                if (row.value) textCY(r, F_13_SB, right, cy, row.value().c_str(), Align::Right);
                break;
              case Row::Slider: {
                const int x0 = rx + 15, x1 = rx + rw - 15, ty = ry + rh - 22;
                const int permille = (row.max > row.min && row.get) ? (row.get() - row.min) * 1000 / (row.max - row.min) : 0;
                constexpr int kThumb = 26;
                const int px = x0 + kThumb / 2 + (x1 - x0 - kThumb) * std::clamp(permille, 0, 1000) / 1000;
                roundBox(r, Box{x0, ty - 4, x1 - x0, 8}, 4, true, 1, 3);
                if (px > x0 + 4) r.fillRoundedRect(x0, ty - 4, px - x0, 8, 4, Color::Black);
                disc(r, px, ty, kThumb, true);
                disc(r, px, ty, kThumb - 4, false);
                if (row.value) textCY(r, F_13_SB, right, titleCY, row.value().c_str(), Align::Right);
                break;
              }
            }
          }
          const int ti = targetOf(Target::RowT, static_cast<int>(bi), static_cast<int>(ri));
          if (ti >= 0 && ti == focus) r.drawRoundedRect(rx + 3, ry + 2, rw - 6, rh - 4, 2, 14, true);
        }
        break;
      }
      case Block::Tiles: {
        const int colW = 212;
        for (size_t i = 0; i < b.tiles.size(); ++i) {
          const Tile& t = b.tiles[i];
          const int ty = by + L.rowY[i], th = L.rowH[i];
          // Column: x of this tile's target box.
          const int ti = targetOf(Target::TileT, static_cast<int>(bi), static_cast<int>(i));
          const Box bx = ti >= 0 ? targets_[ti].box : Box{kX, L.y + L.rowY[i], colW, th};
          const Box tb{bx.x, ty, bx.w, th};
          card(r, tb, 22, ti == focus && ti >= 0);
          if (t.photo) {
            const Box ph{tb.x + 8, ty + 8, tb.w - 16, (tb.w - 16) * 5 / 3};
            t.photo(r, ph.x, ph.y, ph.w, ph.h);
            r.drawRect(ph.x, ph.y, ph.w, ph.h);
            textCY(r, F_12_MD, tb.x + 8, ty + 8 + ph.h + 8 + 9, fit(r, F_12_MD, t.title.c_str(), tb.w - 16).c_str());
            if (t.selected && t.selected()) {
              r.drawRoundedRect(tb.x + 1, ty + 1, tb.w - 2, th - 2, 3, 20, true);
              disc(r, tb.x + tb.w - 22, ty + 22, 26, true);
              iconCenter(r, t.remove ? Ic::Close : Ic::Check, 18, tb.x + tb.w - 22, ty + 22, false);
            }
            continue;
          }
          if (t.wide) {
            iconCircle(r, tb.x + 31, ty + th / 2, S(40), t.icon, 20, false);
            const int tw = tb.w - 100;
            const auto sl = wrapLines(r, F_12_MD, t.sub, tw);
            const int blockH = 17 + 4 + static_cast<int>(sl.size()) * 16;
            int cy0 = ty + th / 2 - blockH / 2 + 9;
            textCY(r, F_14_SB, tb.x + 62, cy0, t.title.c_str());
            for (size_t k = 0; k < sl.size(); ++k) textCY(r, F_12_MD, tb.x + 62, cy0 + 18 + static_cast<int>(k) * 16, sl[k].c_str());
            iconCenter(r, Ic::ChevronRight, 18, tb.x + tb.w - 24, ty + th / 2);
            continue;
          }
          iconCircle(r, tb.x + 14 + 21, ty + 15 + 21, S(40), t.icon, 20, false);
          const int tw = tb.w - 28;
          const auto tl = wrapLines(r, F_14_SB, t.title, tb.w - 36);
          int cy0 = ty + 15 + 42 + 9 + 8;
          for (size_t k = 0; k < tl.size(); ++k) textCY(r, F_14_SB, tb.x + 14, cy0 + static_cast<int>(k) * 17, tl[k].c_str());
          cy0 += static_cast<int>(tl.size()) * 17 + 4;
          const auto sl = wrapLines(r, F_12_MD, t.sub, tw);
          for (size_t k = 0; k < sl.size(); ++k) textCY(r, F_12_MD, tb.x + 14, cy0 - 1 + static_cast<int>(k) * 16, sl[k].c_str());
        }
        break;
      }
      case Block::Empty: {
        card(r, Box{kX, by, kW, L.h}, 22, false);
        iconCircle(r, 240, by + 28 + 26, S(52), b.icon, 24, false);
        textCY(r, F_14_SB, 240, by + 28 + 52 + 16 + 10, b.title.c_str(), Align::Center);
        const auto lines = wrapLines(r, F_12_MD, b.text, kW - 60);
        for (size_t i = 0; i < lines.size(); ++i)
          textCY(r, F_12_MD, 240, by + 28 + 52 + 16 + 20 + 8 + 8 + static_cast<int>(i) * 17, lines[i].c_str(), Align::Center);
        break;
      }
      case Block::Custom:
        if (b.draw) b.draw(r, by);
        break;
    }
  }
  r.setClipRect(oldClip[0], oldClip[1], oldClip[2], oldClip[3]);
}

void Page::drawPopup(const GfxRenderer& r) const {
  popupBoxes_.clear();
  if (!popup_.open) return;
  const Row& row = rowAt(popup_.block, popup_.row);
  const int n = static_cast<int>(row.options.size());
  const int rowH = 46;
  const int w = 340, h = 56 + n * rowH + 14;
  const Box pb{(480 - w) / 2, std::max(60, (800 - h) / 2 - 20), w, h};
  card(r, pb, 22, false, true);
  textCY(r, F_14_SB, pb.x + 22, pb.y + 28, fit(r, F_14_SB, row.title.c_str(), w - 44).c_str());
  r.fillRect(pb.x + 14, pb.y + 50, pb.w - 28, 1, true);
  for (int i = 0; i < n; ++i) {
    const Box ob{pb.x + 10, pb.y + 56 + i * rowH, pb.w - 20, rowH - 4};
    popupBoxes_.push_back(ob);
    const bool sel = i == popup_.sel;
    if (sel) r.fillRoundedRect(ob.x, ob.y, ob.w, ob.h, 14, Color::Black);
    textCY(r, F_14_SB, ob.x + 14, ob.y + ob.h / 2, fit(r, F_14_SB, row.options[i].c_str(), ob.w - 60).c_str(), Align::Left, !sel);
    if (row.index && row.index() == i) iconCenter(r, Ic::Check, 18, ob.x + ob.w - 22, ob.y + ob.h / 2, !sel);
  }
}

void Page::render(const GfxRenderer& r, int dockActive, int focus) const {
  r.clearScreen();
  draw(r, focus);
  r.fillRect(0, 0, 480, 36, false);
  statusBar(r);
  if (dockActive >= 0) dock(r, dockActive, -1);
  drawPopup(r);
}

}  // namespace ex
