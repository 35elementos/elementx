#pragma once

#include <string>

// True when `input[pos]` opens a tag: '<' followed by '/', '!', '?' or a
// letter. Shared with the vocabulary exporter, which scans an HTML definition
// for a safe truncation point without copying it.
bool htmlTagStart(const std::string& input, size_t pos);

// Byte offset of the '>' closing the tag at `pos`, or npos when the tag does
// not close within `limit`. A '>' inside a quoted attribute does not end the
// tag; HTML comments close at '-->'.
size_t htmlTagEnd(const std::string& input, size_t pos, size_t limit);

// Convert an HTML fragment to plain text for the dictionary's plain-text
// fallback. Styling is ignored: block elements become line breaks and HTML
// entities are decoded. A heading becomes a label line of its own: the
// headingMarker byte is written at the start of that line, and the definition
// view draws a line starting with it in bold.
std::string htmlToPlainText(const std::string& html, char headingMarker);
