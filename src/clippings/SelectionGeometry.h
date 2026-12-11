#pragma once

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "components/themes/BaseTheme.h"

namespace selectionGeometry {
// Consume press edges only: display refresh can outlast the input's held-state snapshot.
inline int horizontalIndex(const int selected, const int count, const bool leftPressed, const bool rightPressed,
                           const bool readingOrderRtl = false) {
  if (count <= 0) return -1;
  const int direction = static_cast<int>(rightPressed) - static_cast<int>(leftPressed);
  return std::clamp(selected + (readingOrderRtl ? -direction : direction), 0, count - 1);
}

inline int keepVisible(const int position, const int extent, const int start, const int size) {
  return position < start ? start - position : std::min(0, start + size - position - extent);
}

inline bool atBottomEdge(const Rect safe, const int lineHeight, const int x, const int y) {
  return x >= safe.x && x < safe.x + safe.width && y >= safe.y + safe.height - lineHeight;
}

inline bool nearerWord(const Rect candidate, const Rect current, const int x, const int y) {
  const auto distance = [x, y](const Rect word) {
    return std::pair{std::abs(word.y + word.height / 2 - y), std::max({word.x - x, 0, x - (word.x + word.width)})};
  };
  return distance(candidate) < distance(current);
}

inline bool contains(const Rect rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

// ElementX selection card: a floating card (full safe width minus a margin) that sits above the selected
// passage when there is room, below it otherwise, never leaving the safe area. Its actions are pill buttons
// in a two-column grid anchored to the card's bottom; an odd last button spans the full width.
struct CardLayout {
  int pad = 16;
  int headerH = 26;
  int lineH = 20;
  int buttonH = 40;
  int gap = 8;
};

inline int cardHeight(const CardLayout& l, const int previewLines, const int buttonCount) {
  const int rows = std::max(1, (buttonCount + 1) / 2);
  return l.pad + l.headerH + (previewLines > 0 ? 6 + previewLines * l.lineH : 0) + 10 + rows * l.buttonH +
         (rows - 1) * l.gap + l.pad;
}

inline Rect cardRect(const Rect safe, const int selectionTop, const int selectionBottom, const int height,
                     const int gap, const int margin) {
  const int width = safe.width - 2 * margin;
  int y = selectionTop - gap - height;  // above
  if (y < safe.y) y = selectionBottom + gap;  // below
  y = std::clamp(y, safe.y, std::max(safe.y, safe.y + safe.height - height));
  return Rect{safe.x + margin, y, width, height};
}

inline Rect cardButton(const Rect card, const int index, const int count, const CardLayout& l) {
  const int rows = std::max(1, (count + 1) / 2);
  const int row = index / 2;
  const bool full = (count % 2 == 1) && row == rows - 1;
  const int inner = card.width - 2 * l.pad;
  const int half = (inner - l.gap) / 2;
  const int y = card.y + card.height - l.pad - rows * l.buttonH - (rows - 1) * l.gap + row * (l.buttonH + l.gap);
  if (full) return Rect{card.x + l.pad, y, inner, l.buttonH};
  const int col = index % 2;
  return Rect{card.x + l.pad + col * (half + l.gap), y, half, l.buttonH};
}

inline int cardActionAt(const Rect card, const int count, const CardLayout& l, const int x, const int y) {
  for (int i = 0; i < count; ++i) {
    if (contains(cardButton(card, i, count, l), x, y)) return i;
  }
  return -1;
}
}  // namespace selectionGeometry
