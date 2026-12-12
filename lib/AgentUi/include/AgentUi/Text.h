#pragma once

#include <cstddef>
#include <cstdint>

#include "Canvas.h"

namespace agentui {

// Where a text that does not fit loses its letters (PLAN 6.2): names in the middle
// ("crossp…agentlink"), paths at the start ("…/src/link/Model.cpp"), everything else at the end.
enum class Cut : uint8_t { End, Middle, Start };

// The ellipsis that marks a cut, U+2026 in UTF-8.
constexpr const char* ELLIPSIS = "\xE2\x80\xA6";

// True for the first byte of a UTF-8 character (not a continuation byte).
constexpr bool isCharStart(const char c) { return (static_cast<uint8_t>(c) & 0xC0) != 0x80; }

// Copies `text` (`len` bytes) into `out` (`cap` bytes with its NUL), cut with an ellipsis where it
// is wider than `maxWidth` in `font` or longer than `out`. The cut falls on a character boundary;
// the result is never wider than `maxWidth`, and is empty when not even the ellipsis fits.
// Returns the bytes written, without the NUL.
size_t fitText(const Canvas& canvas, Font font, const char* text, size_t len, int maxWidth, Cut cut, char* out,
               size_t cap);

// One line of wrapped text: a slice of the source and how to place it.
struct LineSpan {
  uint16_t off;    // byte offset in the source
  uint16_t len;    // bytes; 0 for a blank line
  uint8_t kind;    // LINE_FIRST or LINE_CONT; callers may reuse the field once wrapped (a diff's mark)
  uint8_t indent;  // px to the right of the text box's left edge
};
constexpr uint8_t LINE_FIRST = 0;  // the first line of a source line
constexpr uint8_t LINE_CONT = 1;   // a continuation of the source line before it

enum class Wrap : uint8_t {
  Prose,  // breaks between words, drops the spaces at a break
  Code,   // breaks after a space or punctuation, keeps every byte, hangs continuations
};

struct WrapResult {
  size_t count = 0;        // spans written
  bool truncated = false;  // the text went on past `cap` spans
};

// Wraps `text` to `width` px into the caller's `out` (at most `cap` spans). Line breaks are kept,
// a blank line becomes an empty span. Code continuations are indented by the source line's own
// leading space plus `hang` px (at most half the width). A word wider than the line is broken at a
// character.
WrapResult wrapText(const Canvas& canvas, Font font, const char* text, size_t len, int width, Wrap mode, LineSpan* out,
                    size_t cap, int hang = 16);

// Copies `text` into `out` (`cap` bytes with its NUL). A longer text is cut after its last word
// that fits, with an ellipsis; mid-word (on a character boundary) only when the first word does
// not fit. Returns the bytes written, without the NUL.
size_t cutAtWord(const char* text, char* out, size_t cap);

}  // namespace agentui
