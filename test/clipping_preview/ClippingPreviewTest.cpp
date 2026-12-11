#include <Epub/ReaderRenderSpec.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include "ClippingStore.h"
#include "clippings/ClippingPreview.h"
#include "clippings/ClippingText.h"
#include "clippings/SelectionGeometry.h"

namespace {
struct Reader {
  std::string text;
  size_t pos = 0;
  size_t maxRequest = 0;
  int read(char* out, size_t size) {
    maxRequest = std::max(maxRequest, size);
    const size_t count = std::min(size, text.size() - pos);
    std::memcpy(out, text.data() + pos, count);
    pos += count;
    return static_cast<int>(count);
  }
};
struct PreviewOutput {
  std::array<char, clippingPreview::BUFFER_BYTES> buffer{};
  size_t length = 0;

  std::string text() const { return std::string(buffer.data(), length); }
};

bool readPreview(Reader& reader, const size_t remaining, PreviewOutput& out) {
  return clippingPreview::read(reader, remaining, out.buffer.data(), out.buffer.size(), out.length);
}
constexpr const char* ELLIPSIS = "\xe2\x80\xa6";
}  // namespace

TEST(ClippingPreview, ShortTextNormalizesWithoutEllipsis) {
  Reader reader{" \t\r\nhello\r\nworld\t "};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), "hello world");
}

TEST(ClippingPreview, LongTextUsesBoundedReadsAndMarksOmission) {
  Reader reader{std::string(4096, 'x')};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), std::string(256, 'x') + ELLIPSIS);
  EXPECT_LE(reader.pos, 320u);
  EXPECT_LE(reader.maxRequest, 64u);
}

TEST(ClippingPreview, ExactLimitDoesNotClaimOmission) {
  Reader reader{std::string(256, 'x')};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), reader.text);
}

TEST(ClippingPreview, Utf8CodepointsAreNeverSplitAtLimit) {
  for (const auto& codepoint : {std::string("é"), std::string("中"), std::string("😀")}) {
    for (size_t space = 0; space < codepoint.size(); ++space) {
      const std::string prefix(256 - space, 'a');
      Reader reader{prefix + codepoint + "tail"};
      PreviewOutput out;
      ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
      EXPECT_EQ(out.text(), prefix + ELLIPSIS);
    }
  }
}

TEST(ClippingPreview, Utf8CrossesReadChunkBoundary) {
  Reader reader{std::string(63, 'a') + "😀" + "é中"};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), reader.text);
}

TEST(ClippingPreview, LeadingWhitespaceDoesNotConsumePreviewBudget) {
  Reader reader{std::string(600, ' ') + "\xc2\xa0\xe2\x80\x83\xe2\x80\xaf" + std::string(300, 'x')};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), std::string(256, 'x') + ELLIPSIS);
  EXPECT_LE(reader.maxRequest, 64u);
}

TEST(ClippingPreview, UnicodeWhitespaceCollapsesAndTrailingWhitespaceIsDropped) {
  Reader reader{"hello\xc2\xa0\xe2\x80\x83\xe2\x80\xafworld \t"};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), "hello world");
}

TEST(ClippingPreview, AllWhitespaceAndEmptyTextStayEmpty) {
  for (const auto& text : {std::string(), std::string(4096, ' ')}) {
    Reader reader{text};
    PreviewOutput out;
    std::memcpy(out.buffer.data(), "stale", 6);
    out.length = 5;
    ASSERT_TRUE(readPreview(reader, text.size(), out));
    EXPECT_EQ(out.length, 0u);
    EXPECT_EQ(out.buffer[0], '\0');
    EXPECT_EQ(reader.pos, text.size());
  }
}

TEST(ClippingPreview, DoesNotReadFollowingRecord) {
  Reader reader{"oneNEXT_RECORD"};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, 3, out));
  EXPECT_EQ(out.text(), "one");
  EXPECT_EQ(reader.pos, 3u);
}

TEST(ClippingPreview, ShortReadClearsOldAndPartialOutput) {
  Reader reader{std::string(70, 'a')};
  PreviewOutput out;
  std::memcpy(out.buffer.data(), "stale", 6);
  out.length = 5;
  EXPECT_FALSE(readPreview(reader, 128, out));
  EXPECT_EQ(out.length, 0u);
  EXPECT_EQ(out.buffer[0], '\0');
}

TEST(ClippingPreview, InvalidOrIncompleteUtf8FailsWithoutPartialOutput) {
  for (const auto& text : {std::string("a\xff"), std::string("a\xc2"), std::string("a\xc2x")}) {
    Reader reader{text};
    PreviewOutput out;
    EXPECT_FALSE(readPreview(reader, text.size(), out));
    EXPECT_EQ(out.length, 0u);
    EXPECT_EQ(out.buffer[0], '\0');
  }
}

TEST(ClippingPreview, RepeatedReadsReuseFixedStorage) {
  Reader reader{std::string(4096, 'x')};
  PreviewOutput out;
  const char* buffer = out.buffer.data();
  for (int i = 0; i < 3; ++i) {
    reader.pos = 0;
    ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
    EXPECT_EQ(out.buffer.data(), buffer);
  }
}

TEST(ClippingPreview, InternalWhitespaceStillCountsAgainstReadBudget) {
  Reader reader{"hello" + std::string(4000, ' ') + "world"};
  PreviewOutput out;
  ASSERT_TRUE(readPreview(reader, reader.text.size(), out));
  EXPECT_EQ(out.text(), std::string("hello") + ELLIPSIS);
  EXPECT_LE(reader.pos, 320u);
}

TEST(SelectionGeometry, SinglePressSelectsTwoWordsInEitherReadingDirection) {
  for (const bool rtl : {false, true}) {
    // Reading-order indices run left-to-right in LTR and right-to-left in RTL.
    const int x[] = {rtl ? 300 : 100, 200, rtl ? 100 : 300};
    const int anchor = 1;
    int selected = selectionGeometry::horizontalIndex(anchor, 3, false, true, rtl);
    EXPECT_GT(x[selected], x[anchor]);
    EXPECT_EQ(std::abs(selected - anchor) + 1, 2);
    for (int frame = 0; frame < 20; ++frame) {
      // A held key, delayed refresh, and release have no new press edge.
      selected = selectionGeometry::horizontalIndex(selected, 3, false, false, rtl);
      EXPECT_EQ(std::abs(selected - anchor) + 1, 2);
    }
    EXPECT_EQ(selectionGeometry::horizontalIndex(selected, 3, false, true, rtl), selected);
    selected = selectionGeometry::horizontalIndex(selected, 3, true, false, rtl);
    EXPECT_EQ(selected, anchor);
    selected = selectionGeometry::horizontalIndex(selected, 3, true, false, rtl);
    EXPECT_LT(x[selected], x[anchor]);
    EXPECT_EQ(selectionGeometry::horizontalIndex(selected, 3, true, false, rtl), selected);
    EXPECT_EQ(selectionGeometry::horizontalIndex(selected, 3, true, true, rtl), selected);
  }
  EXPECT_EQ(selectionGeometry::horizontalIndex(0, 0, false, true), -1);
}

// The old three-button toolbar (selectionGeometry::actions/button/actionAt) was replaced by the ElementX
// selection card, so these tests cover the card geometry that superseded it.
TEST(SelectionGeometry, CardStaysInsideEveryOrientedSafeArea) {
  const selectionGeometry::CardLayout layout;
  for (const Rect safe :
       {Rect{12, 20, 456, 744}, Rect{20, 12, 744, 456}, Rect{8, 32, 456, 744}, Rect{32, 8, 744, 456}}) {
    for (const int count : {1, 2, 3, 4}) {
      const int height = selectionGeometry::cardHeight(layout, 3, count);
      for (const int top : {safe.y, safe.y + 40, safe.y + safe.height / 2, safe.y + safe.height - 80}) {
        const Rect card = selectionGeometry::cardRect(safe, top, top + 24, height, 10, 8);
        EXPECT_GE(card.x, safe.x);
        EXPECT_GE(card.y, safe.y);
        EXPECT_LE(card.x + card.width, safe.x + safe.width);
        EXPECT_LE(card.y + card.height, safe.y + safe.height);
        if (top - 10 - height >= safe.y) {
          EXPECT_EQ(card.y + card.height, top - 10);  // above when it fits
        }
        for (int i = 0; i < count; ++i) {
          const Rect b = selectionGeometry::cardButton(card, i, count, layout);
          EXPECT_GE(b.x, card.x);
          EXPECT_GE(b.y, card.y);
          EXPECT_LE(b.x + b.width, card.x + card.width);
          EXPECT_LE(b.y + b.height, card.y + card.height);
          EXPECT_EQ(selectionGeometry::cardActionAt(card, count, layout, b.x, b.y), i);
          EXPECT_EQ(selectionGeometry::cardActionAt(card, count, layout, b.x + b.width - 1, b.y + b.height - 1), i);
          EXPECT_EQ(selectionGeometry::cardActionAt(card, count, layout, b.x + b.width, b.y), -1);  // gap / padding
        }
        EXPECT_EQ(selectionGeometry::cardActionAt(card, count, layout, card.x, card.y), -1);
      }
    }
  }
}

TEST(SelectionGeometry, CardOddLastButtonSpansFullWidth) {
  const selectionGeometry::CardLayout layout;
  const Rect card{14, 100, 452, selectionGeometry::cardHeight(layout, 2, 3)};
  const Rect first = selectionGeometry::cardButton(card, 0, 3, layout);
  const Rect second = selectionGeometry::cardButton(card, 1, 3, layout);
  const Rect third = selectionGeometry::cardButton(card, 2, 3, layout);
  EXPECT_EQ(first.y, second.y);
  EXPECT_EQ(first.width, second.width);
  EXPECT_GT(third.y, first.y);
  EXPECT_EQ(third.width, card.width - 2 * layout.pad);
}
