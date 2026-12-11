#include "AgentUi/Text.h"

#include <cstring>

namespace agentui {

namespace {

size_t countChars(const char* text, const size_t len) {
  size_t n = 0;
  for (size_t i = 0; i < len; ++i) n += isCharStart(text[i]) ? 1 : 0;
  return n;
}

// Byte offset of character `index` (len for index == the character count).
size_t charOffset(const char* text, const size_t len, const size_t index) {
  size_t seen = 0;
  for (size_t i = 0; i < len; ++i) {
    if (isCharStart(text[i])) {
      if (seen == index) return i;
      ++seen;
    }
  }
  return len;
}

// The byte after the character that starts at `i`.
size_t nextChar(const char* text, const size_t len, size_t i) {
  ++i;
  while (i < len && !isCharStart(text[i])) ++i;
  return i;
}

// Writes `keep` characters of `text` around an ellipsis into `out`; returns the bytes, or 0 when
// they do not fit in `cap` with the NUL.
size_t compose(const char* text, const size_t len, const size_t chars, const size_t keep, const Cut cut, char* out,
               const size_t cap) {
  size_t head = 0;
  if (cut == Cut::End) {
    head = keep;
  } else if (cut == Cut::Middle) {
    head = (keep + 1) / 2;
  }
  const size_t tail = keep - head;
  const size_t headBytes = charOffset(text, len, head);
  const size_t tailStart = charOffset(text, len, chars - tail);
  const size_t ell = 3;
  const size_t total = headBytes + ell + (len - tailStart);
  if (total + 1 > cap) return 0;
  memcpy(out, text, headBytes);
  memcpy(out + headBytes, ELLIPSIS, ell);
  memcpy(out + headBytes + ell, text + tailStart, len - tailStart);
  out[total] = '\0';
  return total;
}

}  // namespace

size_t fitText(const Canvas& canvas, const Font font, const char* text, const size_t len, const int maxWidth,
               const Cut cut, char* out, const size_t cap) {
  if (cap == 0) return 0;
  out[0] = '\0';
  if (!text || len == 0 || maxWidth <= 0) return 0;
  if (len + 1 <= cap && canvas.textWidth(font, text, len) <= maxWidth) {
    memcpy(out, text, len);
    out[len] = '\0';
    return len;
  }
  const size_t chars = countChars(text, len);
  // The most characters kept beside the ellipsis that still fit, by bisection: a longer keep is
  // never narrower.
  size_t lo = 0;
  size_t hi = chars > 0 ? chars - 1 : 0;
  size_t best = 0;
  bool any = false;
  while (lo <= hi) {
    const size_t mid = lo + (hi - lo) / 2;
    const size_t n = compose(text, len, chars, mid, cut, out, cap);
    if (n > 0 && canvas.textWidth(font, out, n) <= maxWidth) {
      best = mid;
      any = true;
      lo = mid + 1;
    } else {
      if (mid == 0) break;
      hi = mid - 1;
    }
  }
  if (!any) {
    out[0] = '\0';
    return 0;
  }
  return compose(text, len, chars, best, cut, out, cap);
}

namespace {

bool isSpace(const char c) { return c == ' ' || c == '\t'; }

bool isCodeBreak(const char c) {
  return c == ' ' || c == '/' || c == ',' || c == ';' || c == '.' || c == '(' || c == '=' || c == '-' || c == '&' ||
         c == '|' || c == ':';
}

}  // namespace

WrapResult wrapText(const Canvas& canvas, const Font font, const char* text, size_t len, const int width,
                    const Wrap mode, LineSpan* out, const size_t cap, const int hang) {
  WrapResult r;
  if (!text || !out || cap == 0 || width <= 0) return r;
  if (len > 0xFFFF) len = 0xFFFF;
  const bool code = mode == Wrap::Code;
  size_t ls = 0;
  while (ls <= len) {
    size_t le = ls;
    while (le < len && text[le] != '\n') ++le;
    size_t contentEnd = le;
    if (contentEnd > ls && text[contentEnd - 1] == '\r') --contentEnd;
    // The text after the last newline is a line only when it holds something.
    if (ls == len && ls > 0) break;
    if (contentEnd == ls) {
      if (r.count == cap) {
        r.truncated = true;
        return r;
      }
      out[r.count++] = LineSpan{static_cast<uint16_t>(ls), 0, LINE_FIRST, 0};
    } else {
      int contIndent = 0;
      if (code) {
        size_t lead = ls;
        while (lead < contentEnd && isSpace(text[lead])) ++lead;
        contIndent = canvas.textWidth(font, text + ls, lead - ls) + hang;
        if (contIndent > width / 2) contIndent = width / 2;
        if (contIndent > 255) contIndent = 255;
      }
      size_t pos = ls;
      bool first = true;
      while (pos < contentEnd) {
        if (!first && !code) {
          while (pos < contentEnd && isSpace(text[pos])) ++pos;
          if (pos == contentEnd) break;
        }
        const int indent = first ? 0 : contIndent;
        const int avail = width - indent;
        // The furthest break that fits.
        size_t fit = 0;
        for (size_t i = pos; i < contentEnd; i = nextChar(text, contentEnd, i)) {
          const size_t after = nextChar(text, contentEnd, i);
          size_t candidate = 0;
          if (code) {
            if (isCodeBreak(text[i]) || after == contentEnd) candidate = after;
          } else if (after == contentEnd || (isSpace(text[after]) && !isSpace(text[i]))) {
            candidate = after;
          }
          if (candidate == 0) continue;
          if (canvas.textWidth(font, text + pos, candidate - pos) <= avail) {
            fit = candidate;
          } else {
            break;
          }
        }
        if (fit == 0) {
          // A word wider than the line: as many characters as fit, at least one.
          fit = nextChar(text, contentEnd, pos);
          for (size_t i = fit; i < contentEnd; i = nextChar(text, contentEnd, i)) {
            const size_t after = nextChar(text, contentEnd, i);
            if (canvas.textWidth(font, text + pos, after - pos) > avail) break;
            fit = after;
          }
        }
        size_t end = fit;
        if (!code) {
          while (end > pos && isSpace(text[end - 1])) --end;
        }
        if (r.count == cap) {
          r.truncated = true;
          return r;
        }
        out[r.count++] = LineSpan{static_cast<uint16_t>(pos), static_cast<uint16_t>(end - pos),
                                  first ? LINE_FIRST : LINE_CONT, static_cast<uint8_t>(indent)};
        pos = fit;
        first = false;
      }
    }
    if (le >= len) break;
    ls = le + 1;
  }
  return r;
}

size_t cutAtWord(const char* text, char* out, const size_t cap) {
  if (cap == 0) return 0;
  const size_t len = text ? strlen(text) : 0;
  if (len < cap) {
    memcpy(out, text, len);
    out[len] = '\0';
    return len;
  }
  const size_t ell = strlen(ELLIPSIS);
  if (cap <= ell) {
    out[0] = '\0';
    return 0;
  }
  size_t end = cap - 1 - ell;
  while (end > 0 && !isCharStart(text[end])) --end;
  size_t word = end;
  if (text[word] != ' ') {
    while (word > 0 && text[word - 1] != ' ') --word;
  }
  // Drop the spaces and the punctuation the cut leaves before the ellipsis.
  while (word > 0 && strchr(" ,;:.-", text[word - 1])) --word;
  if (word > 0) end = word;
  memcpy(out, text, end);
  memcpy(out + end, ELLIPSIS, ell + 1);
  return end + ell;
}

}  // namespace agentui
