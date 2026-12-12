#include "ExPage.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

namespace ex {
namespace {
constexpr int kX = 22, kW = 436;  // card column
constexpr int kGap = 16;
constexpr int kSwitchW = 54, kSwitchH = 30;
constexpr int kPillH = 38;
// Owner rule (menus sem rolagem): row titles 17-18 px, descriptions 13-14 px. The nearest Montserrat faces we ship
// are now 17 / 14 px (B12: 17 semi added, small Regular/Medium faces dropped).
constexpr int kTitleF = F_20_SB, kDescF = F_14_SB, kValF = F_14_SB, kNoteF = F_14_SB;
constexpr int kDescLH = 18, kNoteLH = 18;
constexpr int kPagerH = 56;
constexpr int kTileTextW = 212 - 14 - 46 - 10 - 8;

void visRange(const Block& b, size_t n, size_t& a, size_t& z) {
  a = 0;
  z = n;
  if (b.perPage > 0 && n > static_cast<size_t>(b.perPage)) {
    a = static_cast<size_t>(b.pg) * b.perPage;
    z = std::min(n, a + b.perPage);
  }
}
size_t blockItems(const Block& b) { return b.kind == Block::Tiles ? b.tiles.size() : b.rows.size(); }

// Select label currently shown in the pill.
std::string selLabel(const Row& r) {
  if (r.value) return r.value();
  const int i = r.index ? r.index() : 0;
  return i >= 0 && i < static_cast<int>(r.options.size()) ? r.options[i] : std::string();
}

int pillWidth(const GfxRenderer& g, const Row& r) {
  const std::string s = selLabel(r);
  return std::min(170, g.getTextWidth(kValF, s.c_str()) + 46);
}

constexpr int kSoonW = 68;

int controlWidth(const GfxRenderer& g, const Row& r, bool inset) {
  if (r.soon) return kSoonW + 12;
  switch (r.kind) {
    case Row::Switch: return kSwitchW + 14;
    case Row::Select: return pillWidth(g, r) + 12;
    case Row::Radio: return 40;
    case Row::Nav: return (inset ? 52 : 34) + (r.value ? g.getTextWidth(kValF, r.value().c_str()) + 8 : 0);
    case Row::Info: return r.value ? g.getTextWidth(kValF, r.value().c_str()) + 20 : 0;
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

int Page::maxScroll() const { return 0; }

void Page::scrollBy(int) { scroll = 0; }

bool Page::hasPager() const {
  for (size_t i = 0; i < lay_.size() && i < blocks.size(); ++i)
    if (lay_[i].pagerY >= 0) return true;
  return false;
}

bool Page::pageBy(int dir) {
  for (size_t i = 0; i < blocks.size() && i < lay_.size(); ++i) {
    if (lay_[i].pagerY < 0) continue;
    const int np = std::clamp(blocks[i].pg + dir, 0, lay_[i].pages - 1);
    if (np == blocks[i].pg) return false;
    blocks[i].pg = np;
    pagerPg = np;
    return true;
  }
  return false;
}

void Page::layout(const GfxRenderer& g) {
  targets_.clear();
  lay_.assign(blocks.size(), BlockLay{});
  int y;
  if (root) {
    y = 126;
  } else {
    targets_.push_back({Target::Back, -1, -1, Box{41 - 26, 77 - 26, 52, 52}});
    y = 113;
  }
  bool afterSec = false;
  for (size_t bi = 0; bi < blocks.size(); ++bi) {
    Block& b = blocks[bi];
    BlockLay& L = lay_[bi];
    if (bi > 0 && !afterSec) y += kGap;
    afterSec = false;
    L.y = y;
    if (b.perPage > 0 && (b.kind == Block::Card || b.kind == Block::Tiles) && blockItems(b) > 0) {
      const int np = static_cast<int>((blockItems(b) + b.perPage - 1) / b.perPage);
      b.pg = std::clamp(pagerPg, 0, np - 1);
      pagerPg = b.pg;
    }
    switch (b.kind) {
      case Block::Sec:
        y += 22;
        afterSec = true;
        y += 6;
        L.h = 22;
        continue;
      case Block::Note: {
        const auto lines = wrapLines(g, kNoteF, b.text, kW - 8);
        L.h = static_cast<int>(lines.size()) * kNoteLH + 2;
        break;
      }
      case Block::Seg: {
        L.h = 56;  // touch target >= 52
        targets_.push_back({Target::SegT, static_cast<int>(bi), 0, Box{kX, y, kW, 56}});
        break;
      }
      case Block::Buttons: {
        L.h = 56;
        const int n = static_cast<int>(b.btns.size());
        const int bw = (kW - (n - 1) * 10) / std::max(1, n);
        for (int i = 0; i < n; ++i)
          if (!b.btns[i].soon) targets_.push_back({Target::BtnT, static_cast<int>(bi), i, Box{kX + i * (bw + 10), y, bw, 56}});
        break;
      }
      case Block::Card: {
        int cy = b.pad;
        const bool inset = b.pad > 0;
        L.rowY.assign(b.rows.size(), 0);
        L.rowH.assign(b.rows.size(), 0);
        size_t ra, rz;
        visRange(b, b.rows.size(), ra, rz);
        for (size_t ri = ra; ri < rz; ++ri) {
          const Row& r = b.rows[ri];
          int h;
          const int lead = textLeft(r, inset);
          const int textW = kW - lead - controlWidth(g, r, inset) - 6;
          const int dl = r.desc.empty() ? 0 : static_cast<int>(wrapLines(g, kDescF, r.desc, textW).size());
          const int content = 26 + (dl ? 3 + dl * kDescLH : 0);
          const bool lead_ = !r.avatar.empty() || r.icon != Ic::Count;
          if (r.kind == Row::Slider) h = 78 + dl * kDescLH;
          else h = std::max(lead_ ? 72 : 60, content + 30);
          L.rowY[ri] = cy;
          L.rowH[ri] = h;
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
          // Album grid: 3 large portrait cells per row (3:5 picture with its name underneath), paged.
          constexpr int kCols = 3, kGap = 14;
          const int cw = (kW - (kCols - 1) * kGap) / kCols, h = cw * 5 / 3 + 30;
          size_t ta, tz;
          visRange(b, b.tiles.size(), ta, tz);
          for (size_t k = ta; k < tz; ++k) {
            const int j = static_cast<int>(k - ta);
            const int c = j % kCols, rr = j / kCols;
            L.rowY[k] = rr * (h + 10);
            L.rowH[k] = h;
            targets_.push_back(
                {Target::TileT, static_cast<int>(bi), static_cast<int>(k), Box{kX + c * (cw + kGap), y + rr * (h + 10), cw, h}});
          }
          const int rows = static_cast<int>((tz - ta + kCols - 1) / kCols);
          L.h = rows * (h + 10) - 10;
          break;
        }
        auto tileH = [&](const Tile& t) {
          if (t.photo) return 154;
          // Compact horizontal tile (Caixa de ferramentas fits one screen): icon circle left, text right.
          if (t.sub.empty()) {  // title-only tile: larger title, centred
            const int tl = static_cast<int>(wrapLines(g, F_17_SB, t.title, kTileTextW).size());
            return std::max(84, 28 + tl * 22);
          }
          const int tl = static_cast<int>(wrapLines(g, F_14_SB, t.title, kTileTextW).size());
          const int sl = static_cast<int>(wrapLines(g, F_14_SB, t.sub, kTileTextW).size());
          return std::max(84, 22 + tl * 18 + 3 + sl * 16);
        };
        while (i < b.tiles.size()) {
          const Tile& t = b.tiles[i];
          if (t.wide) {
            const int sl = t.sub.empty() ? 0 : static_cast<int>(wrapLines(g, F_14_SB, t.sub, kW - 100).size());
            const int h = t.sub.empty() ? 70 : std::max(64, 30 + 17 + 4 + sl * 16 + 14);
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
        const auto lines = wrapLines(g, F_14_SB, b.text, kW - 60);
        L.h = 28 + 52 + 16 + 20 + 8 + static_cast<int>(lines.size()) * 17 + 28;
        break;
      }
      case Block::Custom: L.h = b.customH; break;
    }
    if (b.perPage > 0 && (b.kind == Block::Card || b.kind == Block::Tiles) && blockItems(b) > static_cast<size_t>(b.perPage)) {
      L.pages = static_cast<int>((blockItems(b) + b.perPage - 1) / b.perPage);
      L.pagerY = L.h + 8;
      L.h += 8 + kPagerH;
      const int py = y + L.pagerY;
      if (b.pg > 0) targets_.push_back({Target::PageT, static_cast<int>(bi), 0, Box{240 - 112, py, 80, kPagerH}});
      if (b.pg < L.pages - 1) targets_.push_back({Target::PageT, static_cast<int>(bi), 1, Box{240 + 32, py, 80, kPagerH}});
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

bool Page::pressBox(int t, int x, Box& out, int& rad) const {
  if (t < 0 || t >= targetCount()) return false;
  const Target& tg = targets_[t];
  Box b = tg.box;
  b.y -= scroll;
  switch (tg.kind) {
    case Target::Back: out = Box{41 - 20, 77 - 20, 40, 40}; rad = 20; return true;
    case Target::PageT: out = b; rad = b.h / 2; return true;
    case Target::BtnT: out = b; rad = b.h / 2; return true;
    case Target::TileT: out = b; rad = 22; return true;
    case Target::SegT: {
      const int n = std::max<int>(1, static_cast<int>(blocks[tg.block].options.size()));
      int i = x >= 0 ? (x - b.x) * n / b.w
                     : (blocks[tg.block].index ? blocks[tg.block].index() : 0);
      i = std::clamp(i, 0, n - 1);
      out = Box{b.x + i * b.w / n, b.y, b.w / n, b.h};
      rad = b.h / 2;
      return true;
    }
    case Target::RowT: {
      if (rowAt(tg.block, tg.row).kind == Row::Slider) return false;
      out = Box{b.x + 3, b.y + 2, b.w - 6, b.h - 4};
      rad = 14;
      return true;
    }
  }
  return false;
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
    case Target::PageT: pageBy(tg.row == 0 ? -1 : 1); return true;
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

void Page::popupPage(int dir) {
  if (!popup_.open) return;
  const int n = static_cast<int>(rowAt(popup_.block, popup_.row).options.size());
  popup_.sel = std::clamp((popup_.sel / kPopupPer + dir) * kPopupPer, 0, n - 1);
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
  const int n = static_cast<int>(rowAt(popup_.block, popup_.row).options.size());
  if (popupPrev_.w > 0 && popupPrev_.contains(x, y)) {
    popup_.sel = std::max(0, (popup_.sel / kPopupPer - 1) * kPopupPer);
    return true;
  }
  if (popupNext_.w > 0 && popupNext_.contains(x, y)) {
    popup_.sel = std::min(n - 1, (popup_.sel / kPopupPer + 1) * kPopupPer);
    return true;
  }
  for (size_t i = 0; i < popupBoxes_.size(); ++i) {
    if (popupBoxes_[i].w > 0 && popupBoxes_[i].contains(x, y)) {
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
    textCY(r, F_28_SB, X(20), 74 + oy, title.c_str());
    if (!subtitle.empty()) textCY(r, F_14_SB, X(20), 100 + oy, subtitle.c_str());
  } else {
    iconCircle(r, 41, 77 + oy, S(40), Ic::ChevronLeft, 20, false, focus == 0);
    textCY(r, F_28_SB, 72, 77 + oy, title.c_str());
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
        textCY(r, F_14_SB, kX + 4, by + 11, b.text.c_str());
        break;
      case Block::Note: {
        const auto lines = wrapLines(r, kNoteF, b.text, kW - 8);
        for (size_t i = 0; i < lines.size(); ++i) textCY(r, kNoteF, kX + 4, by + 9 + static_cast<int>(i) * kNoteLH, lines[i].c_str());
        break;
      }
      case Block::Seg: {
        const Box sb{kX, by, kW, 56};
        card(r, sb, 28, focus >= 0 && targetOf(Target::SegT, static_cast<int>(bi), 0) == focus);
        const int n = static_cast<int>(b.options.size());
        const int cur = b.index ? b.index() : 0;
        const int sw = (kW - 8) / std::max(1, n);
        for (int i = 0; i < n; ++i) {
          const Box cell{kX + 4 + i * sw, by + 4, sw, 48};
          if (i == cur) r.fillRoundedRect(cell.x, cell.y, cell.w, cell.h, 24, Color::Black);
          textCY(r, F_14_SB, cell.x + cell.w / 2, cell.y + cell.h / 2, b.options[i].c_str(), Align::Center, i != cur);
        }
        break;
      }
      case Block::Buttons: {
        const int n = static_cast<int>(b.btns.size());
        const int bw = (kW - (n - 1) * 10) / std::max(1, n);
        for (int i = 0; i < n; ++i) {
          const Btn& bt = b.btns[i];
          const Box bb{kX + i * (bw + 10), by, bw, 56};
          const bool f = !bt.soon && targetOf(Target::BtnT, static_cast<int>(bi), i) == focus && focus >= 0;
          tile(r, bb, 28, bt.primary && !bt.soon, f);
          const std::string lab = fit(r, F_14_SB, bt.label.c_str(), bw - 20);
          if (bt.soon) {
            textCY(r, F_14_SB, bb.x + bb.w / 2, bb.y + bb.h / 2 - 7, lab.c_str(), Align::Center);
            textCY(r, F_14_SB, bb.x + bb.w / 2, bb.y + bb.h / 2 + 10, T("EM BREVE", "SOON"), Align::Center);
          } else {
            textCY(r, F_14_SB, bb.x + bb.w / 2, bb.y + bb.h / 2, lab.c_str(), Align::Center, !bt.primary);
          }
        }
        break;
      }
      case Block::Card: {
        const bool inset = b.pad > 0;
        card(r, Box{kX, by, kW, L.h}, 22, false);
        size_t ra, rz;
        visRange(b, b.rows.size(), ra, rz);
        for (size_t ri = ra; ri < rz; ++ri) {
          const Row& row = b.rows[ri];
          const int ry = by + L.rowY[ri], rh = L.rowH[ri];
          const int cy = ry + rh / 2;
          const int rx = kX, rw = kW;
          if (ri > ra) r.fillRect(rx + 15, ry, rw - 30, 1, true);
          const bool lead = !row.avatar.empty() || row.icon != Ic::Count;
          const int tx = rx + textLeft(row, inset);
          const int ctrl = controlWidth(r, row, inset);
          const int textW = rw - textLeft(row, inset) - ctrl - 6;
          const auto dlines = row.desc.empty() ? std::vector<std::string>{} : wrapLines(r, kDescF, row.desc, textW);
          const int right = rx + rw - 16;
          const bool hasDesc = !dlines.empty();
          int titleCY = cy;
          if (hasDesc) {
            const int blockH = 29 + static_cast<int>(dlines.size()) * kDescLH;
            titleCY = cy - blockH / 2 + 13;
            if (row.kind == Row::Slider) titleCY = ry + 26;
            for (size_t i = 0; i < dlines.size(); ++i)
              textCY(r, kDescF, tx, titleCY + 27 + static_cast<int>(i) * kDescLH, dlines[i].c_str());
          }
          if (row.kind == Row::Slider) titleCY = ry + 26;
          // Leading icon / avatar.
          if (!row.avatar.empty()) {
            disc(r, rx + 37, cy, S(40), true);
            textCY(r, F_14_SB, rx + 37, cy, row.avatar.c_str(), Align::Center, false);
          } else if (row.icon != Ic::Count) {
            iconCircle(r, rx + 37, cy, S(40), row.icon, 20, false);
          }
          (void)lead;
          // 20 px titles; a long title beside a control steps down to 17 px before it would be cut with an ellipsis.
          const int titleF = r.getTextWidth(kTitleF, row.title.c_str()) <= textW ? kTitleF : F_17_SB;
          const std::string titleFit = fit(r, titleF, row.title.c_str(), textW);
          textCY(r, titleF, tx, titleCY, titleFit.c_str());
          // Control.
          if (row.soon) {
            const Box pb{right - kSoonW, cy - 11, kSoonW, 22};
            roundBox(r, pb, 11, true, 1, 3);
            textCY(r, F_14_SB, pb.x + pb.w / 2, pb.y + pb.h / 2, T("EM BREVE", "SOON"), Align::Center);
          } else {
            switch (row.kind) {
              case Row::Switch: drawSwitch(r, right - kSwitchW / 2, cy, row.on && row.on()); break;
              case Row::Select: {
                const int pw = pillWidth(r, row);
                const Box pb{right - pw, cy - kPillH / 2, pw, kPillH};
                roundBox(r, pb, kPillH / 2, true, 1, 3);
                const std::string s = fit(r, kValF, selLabel(row).c_str(), pw - 44);
                textCY(r, kValF, pb.x + 15, cy, s.c_str());
                chevronDown(r, pb.x + pb.w - 17, cy);
                break;
              }
              case Row::Radio: {
                const bool sel = row.on && row.on();
                disc(r, right - 12, cy, 24, true);
                if (sel) iconCenter(r, Ic::Check, 20, right - 12, cy, false);
                else disc(r, right - 12, cy, 22, false);
                break;
              }
              case Row::Nav: {
                const int chev = 20;
                const int ccx = inset ? rx + rw - 35 : rx + rw - 15 - chev / 2;
                iconCenter(r, row.rotateIcon ? Ic::Rotate : Ic::ChevronRight, chev, ccx, cy);
                if (row.value) textCY(r, kValF, ccx - chev / 2 - 8, cy, row.value().c_str(), Align::Right);
                break;
              }
              case Row::Info:
                if (row.value) textCY(r, kValF, right, cy, row.value().c_str(), Align::Right);
                break;
              case Row::Slider: {
                const int x0 = rx + 15, x1 = rx + rw - 15, ty = ry + rh - 24;
                const int permille = (row.max > row.min && row.get) ? (row.get() - row.min) * 1000 / (row.max - row.min) : 0;
                constexpr int kThumb = 26;
                const int px = x0 + kThumb / 2 + (x1 - x0 - kThumb) * std::clamp(permille, 0, 1000) / 1000;
                roundBox(r, Box{x0, ty - 4, x1 - x0, 8}, 4, true, 1, 3);
                if (px > x0 + 4) r.fillRoundedRect(x0, ty - 4, px - x0, 8, 4, Color::Black);
                disc(r, px, ty, kThumb, true);
                disc(r, px, ty, kThumb - 4, false);
                if (row.value) textCY(r, kValF, right, titleCY, row.value().c_str(), Align::Right);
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
        size_t ta, tz;
        visRange(b, b.tiles.size(), ta, tz);
        for (size_t i = ta; i < tz; ++i) {
          const Tile& t = b.tiles[i];
          const int ty = by + L.rowY[i], th = L.rowH[i];
          // Column: x of this tile's target box.
          const int ti = targetOf(Target::TileT, static_cast<int>(bi), static_cast<int>(i));
          const Box bx = ti >= 0 ? targets_[ti].box : Box{kX, L.y + L.rowY[i], colW, th};
          const Box tb{bx.x, ty, bx.w, th};
          if (t.photo) {
            // Picture fills the cell (no rounded card cutting into it); a thin frame, the name centred below.
            const Box ph{tb.x, ty, tb.w, tb.w * 5 / 3};
            t.photo(r, ph.x, ph.y, ph.w, ph.h);
            r.drawRect(ph.x, ph.y, ph.w, ph.h);
            if (ti == focus && ti >= 0) r.drawRect(ph.x - 3, ph.y - 3, ph.w + 6, ph.h + 6, 2, true);
            textCY(r, F_14_SB, tb.x + tb.w / 2, ty + ph.h + 16, fit(r, F_14_SB, t.title.c_str(), tb.w).c_str(), Align::Center);
            if (t.selected && t.selected()) {
              disc(r, ph.x + ph.w - 18, ph.y + 18, 28, true);
              iconCenter(r, t.remove ? Ic::Close : Ic::Check, 20, ph.x + ph.w - 18, ph.y + 18, false);
            }
            continue;
          }
          card(r, tb, 22, ti == focus && ti >= 0);
          if (t.wide) {
            if (t.sub.empty()) iconCircle(r, tb.x + 37, ty + th / 2, S(44), t.icon, 22, false);
            else iconCircle(r, tb.x + 31, ty + th / 2, S(40), t.icon, 20, false);
            const int tw = tb.w - 100;
            if (t.sub.empty()) {
              textCY(r, F_20_SB, tb.x + 70, ty + th / 2, fit(r, F_20_SB, t.title.c_str(), tw - 8).c_str());
              iconCenter(r, Ic::ChevronRight, 20, tb.x + tb.w - 24, ty + th / 2);
              continue;
            }
            const auto sl = wrapLines(r, F_14_SB, t.sub, tw);
            const int blockH = 17 + 4 + static_cast<int>(sl.size()) * 16;
            int cy0 = ty + th / 2 - blockH / 2 + 9;
            textCY(r, F_14_SB, tb.x + 62, cy0, t.title.c_str());
            for (size_t k = 0; k < sl.size(); ++k) textCY(r, F_14_SB, tb.x + 62, cy0 + 18 + static_cast<int>(k) * 16, sl[k].c_str());
            iconCenter(r, Ic::ChevronRight, 20, tb.x + tb.w - 24, ty + th / 2);
            continue;
          }
          iconCircle(r, tb.x + 14 + 23, ty + th / 2, S(44), t.icon, 24, false);
          if (t.sub.empty()) {
            const auto tl = wrapLines(r, F_17_SB, t.title, kTileTextW);
            const int n = static_cast<int>(tl.size());
            const int tx = tb.x + 14 + 46 + 10;
            for (int k = 0; k < n; ++k) textCY(r, F_17_SB, tx, ty + th / 2 + (2 * k - (n - 1)) * 11, tl[k].c_str());
            continue;
          }
          const auto tl = wrapLines(r, F_14_SB, t.title, kTileTextW);
          const auto sl = wrapLines(r, F_14_SB, t.sub, kTileTextW);
          const int blockH = static_cast<int>(tl.size()) * 18 + 3 + static_cast<int>(sl.size()) * 16;
          int cy0 = ty + th / 2 - blockH / 2 + 9;
          const int tx = tb.x + 14 + 46 + 10;
          for (size_t k = 0; k < tl.size(); ++k) textCY(r, F_14_SB, tx, cy0 + static_cast<int>(k) * 18, tl[k].c_str());
          cy0 += static_cast<int>(tl.size()) * 18 + 3 - 1;
          for (size_t k = 0; k < sl.size(); ++k) textCY(r, F_14_SB, tx, cy0 + 7 + static_cast<int>(k) * 16, sl[k].c_str());
        }
        break;
      }
      case Block::Empty: {
        card(r, Box{kX, by, kW, L.h}, 22, false);
        iconCircle(r, 240, by + 28 + 26, S(52), b.icon, 24, false);
        textCY(r, F_14_SB, 240, by + 28 + 52 + 16 + 10, b.title.c_str(), Align::Center);
        const auto lines = wrapLines(r, F_14_SB, b.text, kW - 60);
        for (size_t i = 0; i < lines.size(); ++i)
          textCY(r, F_14_SB, 240, by + 28 + 52 + 16 + 20 + 8 + 8 + static_cast<int>(i) * 17, lines[i].c_str(), Align::Center);
        break;
      }
      case Block::Custom:
        if (b.draw) b.draw(r, by);
        break;
    }
    if (L.pagerY >= 0) {
      const int py = by + L.pagerY, pcy = py + kPagerH / 2;
      char pgs[16];
      snprintf(pgs, sizeof(pgs), "%d/%d", b.pg + 1, L.pages);
      textCY(r, F_14_SB, 240, pcy, pgs, Align::Center);
      const int fp = [&] {
        for (int i = 0; i < targetCount(); ++i)
          if (targets_[i].kind == Target::PageT && targets_[i].block == static_cast<int>(bi) && i == focus) return targets_[i].row;
        return -1;
      }();
      if (b.pg > 0) iconCircle(r, 240 - 68, pcy, S(40), Ic::ChevronLeft, 20, false, fp == 0);
      if (b.pg < L.pages - 1) iconCircle(r, 240 + 68, pcy, S(40), Ic::ChevronRight, 20, false, fp == 1);
    }
  }
  r.setClipRect(oldClip[0], oldClip[1], oldClip[2], oldClip[3]);
}

void Page::drawPopup(const GfxRenderer& r) const {
  popupBoxes_.clear();
  popupPrev_ = popupNext_ = Box{0, 0, 0, 0};
  if (!popup_.open) return;
  const Row& row = rowAt(popup_.block, popup_.row);
  const int n = static_cast<int>(row.options.size());
  const int pages = (n + kPopupPer - 1) / kPopupPer;
  const int page = std::clamp(popup_.sel, 0, n - 1) / kPopupPer;
  const int first = page * kPopupPer, last = std::min(n, first + kPopupPer);
  const int rowH = 56;
  const int w = 380, h = 62 + (last - first) * rowH + (pages > 1 ? 64 : 12);
  const Box pb{(480 - w) / 2, std::max(60, (700 - h) / 2), w, h};
  card(r, pb, 22, false, true);
  textCY(r, kTitleF, pb.x + 22, pb.y + 30, fit(r, kTitleF, row.title.c_str(), w - 44).c_str());
  r.fillRect(pb.x + 14, pb.y + 54, pb.w - 28, 1, true);
  // popupBoxes_ is indexed by absolute option number (empty boxes for options on other pages).
  popupBoxes_.assign(n, Box{0, 0, 0, 0});
  for (int i = first; i < last; ++i) {
    const Box ob{pb.x + 10, pb.y + 60 + (i - first) * rowH, pb.w - 20, rowH - 4};
    popupBoxes_[i] = ob;
    const bool sel = i == popup_.sel;
    if (sel) r.fillRoundedRect(ob.x, ob.y, ob.w, ob.h, 14, Color::Black);
    textCY(r, kValF, ob.x + 14, ob.y + ob.h / 2, fit(r, kValF, row.options[i].c_str(), ob.w - 60).c_str(), Align::Left, !sel);
    if (row.index && row.index() == i) iconCenter(r, Ic::Check, kIconS, ob.x + ob.w - 22, ob.y + ob.h / 2, !sel);
  }
  if (pages > 1) {
    const int py = pb.y + pb.h - 60, pcy = py + 28;
    char pgs[16];
    snprintf(pgs, sizeof(pgs), "%d/%d", page + 1, pages);
    textCY(r, F_14_SB, 240, pcy, pgs, Align::Center);
    if (page > 0) {
      iconCircle(r, 240 - 68, pcy, S(40), Ic::ChevronLeft, 20, false);
      popupPrev_ = Box{240 - 108, py, 80, 56};
    }
    if (page < pages - 1) {
      iconCircle(r, 240 + 68, pcy, S(40), Ic::ChevronRight, 20, false);
      popupNext_ = Box{240 + 28, py, 80, 56};
    }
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
