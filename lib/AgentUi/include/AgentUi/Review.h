#pragma once

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Parts.h"
#include "Text.h"
#include "Tokens.h"

// Review (PLAN 7.9, REFINE.md 6.8): one text paged full screen. A diff to approve, a plan, a request's
// full text or a long command, or an agent's last message. The text is indexed once into line spans
// (wrapped, marked, indented), then paged without the link. The page: the head in one font (back, the
// agent's name, the countdown, the battery); a path line (the kind's glyph, a diff's path and its
// counts); the lines; a foot line (the page dots, or a notice). A request's last page has the Focus
// bar's two answer cells in the same boxes as the Request page (Deny left, Allow right, no More); a
// message's last page has Type and On PC. Built in loop(), laid out from Tokens only, drawn through a
// Canvas.
namespace agentui {

// What the text is, which decides how it is read and drawn.
enum class ReviewKind : uint8_t {
  Diff,     // a review body with line marks (core PROTOCOL.md, the review body): Fine, a gutter
  Plan,     // a review body that is prose: Read
  Text,     // a request's full text: Read
  Command,  // a request's full text that is a shell command: Fine, no gutter
  Message,  // an agent's last message: Read
};
// Drawn in Fine on its 24 px pitch (27 lines a page) rather than Read on 40 (16).
constexpr bool reviewIsCode(const ReviewKind k) { return k == ReviewKind::Diff || k == ReviewKind::Command; }

// A span's line kind, in LineSpan::kind once indexed; REVIEW_CONT marks a wrapped continuation.
enum ReviewLine : uint8_t {
  RL_PATH = 0,      // a diff's first line: on Review's path line; in Focus's content, CodeBold cut at the start
  RL_HUNK = 1,      // "@" or "@ 41": a dashed hairline, the line number (the span) in Fine
  RL_CONTEXT = 2,   // " ": Code
  RL_ADDED = 3,     // "+": a solid bar in the gutter, CodeBold
  RL_REMOVED = 4,   // "-": a hollow bar, Code (not struck: P1-17)
  RL_LEFT_OUT = 5,  // "~ 9": a dotted hairline, the count (the span) in Fine
  RL_PROSE = 6,     // Body
  RL_CODE = 7,      // a command: Code
};
constexpr uint8_t REVIEW_CONT = 0x80;
constexpr uint8_t REVIEW_LINE_MASK = 0x0F;
inline uint8_t reviewLine(const LineSpan& s) { return s.kind & REVIEW_LINE_MASK; }
inline bool reviewCont(const LineSpan& s) { return (s.kind & REVIEW_CONT) != 0; }

constexpr size_t REVIEW_TEXT_MAX = 4096;  // the protocol's detail and review limit (DETAIL_MAX)
constexpr size_t REVIEW_SPANS = 700;

constexpr int REVIEW_GUTTER = 16;      // a diff's mark column
constexpr int REVIEW_BAR_W = 4;        // the added / removed bar in it
constexpr int REVIEW_INDENT_STEP = 5;  // px per leading space
constexpr int REVIEW_INDENT_MAX = 80;
constexpr int REVIEW_HANG = 10;         // a wrapped code line continues this much further in
constexpr int REVIEW_CODE_LINES = 27;   // a page of Fine on its 24 px pitch
constexpr int REVIEW_CODE_LAST = 23;    // a last page with cells: the lines end above the notice line
constexpr int REVIEW_PROSE_LINES = 16;  // a page of Read on its 40 px pitch
constexpr int REVIEW_PROSE_LAST = 14;   // a last page with cells

// The text and its line index in one block: on the reader it is allocated whole when Review opens
// (over 4 KB, so it lands in PSRAM) and freed when it closes.
struct ReviewText {
  char text[REVIEW_TEXT_MAX + 1] = {};
  LineSpan spans[REVIEW_SPANS] = {};
  uint16_t len = 0;
  uint16_t count = 0;    // spans in use
  uint16_t dropped = 0;  // source lines past the cap: the last span is then a left-out line with len 0
  ReviewKind kind = ReviewKind::Message;
};

// Copies `len` bytes of `text` into `out` (cut at REVIEW_TEXT_MAX on a character boundary) and
// clears the index.
void setReviewText(ReviewText& out, ReviewKind kind, const char* text, size_t len);

// Builds the index of `rt`'s text for a text box `width` px wide: a diff by its line marks (a line
// with no valid mark is context, CR before LF is dropped, leading spaces become 5 px of indent each,
// at most 80, a wrapped line continues 10 px further in); prose wrapped between words; a command
// wrapped as code. Trailing blank lines are dropped. At REVIEW_SPANS the rest is counted in
// `dropped` and shown as one left-out line. Needs the canvas's metrics (the render lock on the
// reader).
void indexReview(const Canvas& canvas, int width, ReviewText& rt);

// The same index of `len` bytes of `text` read as `kind`, into the caller's `spans` (at most `cap`,
// the last kept for the left-out line), for a smaller holder than ReviewText (Focus's content box).
struct ReviewIndex {
  uint16_t count = 0;    // spans written
  uint16_t dropped = 0;  // source lines past the cap
};
ReviewIndex indexReviewText(const Canvas& canvas, int width, ReviewKind kind, const char* text, size_t len,
                            LineSpan* spans, size_t cap);

// Draws one indexed line of `source` at `y` in `box`, as Review draws it: a diff's path, hunk and
// left-out rules, its gutter marks, prose or code. `dropped` is the index's left-out count.
void drawReviewLine(Canvas& canvas, const Box& box, int lineH, const char* source, uint16_t dropped,
                    const LineSpan& span, int y);

// The lines Review pages: a diff's path is on the path line, so its pages start after it.
int reviewFirst(const ReviewText& rt);
int reviewLines(const ReviewText& rt);

// Pages for `count` spans with `perPage` lines a page and `perLast` on the last (its buttons take
// the rest). A text whose end fits a full page but not the last one gets a page of buttons alone.
int reviewPages(int count, int perPage, int perLast);

// ---- The view.

enum class ReviewState : uint8_t {
  Loading,  // the text is not in yet: the hourglass on the foot line
  Ready,
  Empty,  // nothing to show (privacy, or no text came): the kind's glyph on the path line alone
};
enum class ReviewActions : uint8_t {
  None,
  Answer,   // Deny (a tap) and Allow (a hold)
  Message,  // Type (when the keyboard can type) and On PC
};
enum class ReviewButton : uint8_t { None, Allow, Deny, Keys, OnPc };

struct ReviewView {
  ReviewKind kind = ReviewKind::Message;
  ReviewState state = ReviewState::Loading;
  ReviewActions actions = ReviewActions::None;
  bool request = false;    // a request's review: the countdown in the head
  bool cleared = false;    // the request left the reader: no cells, the monitor-check and `clearedText`
  bool lost = false;       // the link is down: the lost band, no cells
  bool keys = false;       // Message: the keyboard can type into the session
  bool hasCounts = false;  // Diff: added and removed lines are known
  bool holdHint = false;   // Allow was let go too early: its hold mark inverted, `holdText` on the foot line
  uint8_t tool = 0;        // CallKind of a Text or Command request
  int8_t battery = -1;
  ReviewButton armed = ReviewButton::None;    // a hold reached its time: the cell black
  ReviewButton refused = ReviewButton::None;  // the daemon refused it: the warning and `reason` on the foot line
  uint32_t leftS = 0;                         // the answer window's seconds left as of this paint; 0 = none
  uint32_t addN = 0;
  uint32_t delN = 0;
  uint16_t page = 0;
  uint16_t pages = 1;
  char name[33] = {};
  const char* holdText = nullptr;     // with holdHint, from tr(): what to do
  const char* clearedText = nullptr;  // from tr(): answered on the PC
  const char* keysWord = nullptr;     // from tr(): Type's word
  const char* pcWord = nullptr;       // from tr(): On PC's word
  char reason[48] = {};
  const ReviewText* body = nullptr;  // Ready: the indexed text (the caller's block)
};

// ---- The layout. From Tokens only: the same on the panel and on the PC.

struct ReviewLayout {
  v2::HeadLayout head;  // back, the name, the countdown (a request), the battery
  Box path;             // the path line: the kind's glyph, a diff's path, its counts
  Box body;             // everything under the head: the page turns here
  Box text;             // the lines of a page
  Box foot;             // the foot line of a page without cells: the dots or a notice
  Box notice;           // the foot line of a last page with cells: the notice line above the bar
  v2::BarLayout bar;    // the Focus bar's boxes; its middle slot is never used here
  Box action[2];        // Allow and Deny (Deny in the left cell), or Type and On PC (On PC in the right cell)
  int lineH = 0;
  int perPage = 1;
  int perLast = 1;
  bool code = false;
  bool hasActions = false;
};

void layoutReview(const Box& area, const ReviewView& view, ReviewLayout& out);
// The foot line `view`'s page draws in: the notice line on a last page with cells, else the foot.
const Box& reviewFoot(const ReviewLayout& layout, const ReviewView& view);
void drawReview(Canvas& canvas, const ReviewLayout& layout, const ReviewView& view);

// What a tap at (x, y) does: the cells on the last page while they are drawn; otherwise the right two
// thirds under the head turn to the next page and the left third to the previous one.
enum class ReviewHit : uint8_t { None, Back, Next, Prev, Allow, Deny, Keys, OnPc };
ReviewHit hitReview(const ReviewLayout& layout, const ReviewView& view, int x, int y);
// The cells are drawn: a last page with cells, the text in, the request live and the link up.
bool reviewCells(const ReviewLayout& layout, const ReviewView& view);

// What the repaint gate compares: urgent is the text arriving and its request clearing (or the
// link going); all is everything drawn.
uint32_t urgentHash(const ReviewView& view);
uint32_t allHash(const ReviewView& view);

// PLAN 11.1: the view and layout within 1 KB; the text and index in one block of 8.5 KB.
static_assert(sizeof(ReviewView) + sizeof(ReviewLayout) <= 1024, "the Review view and layout fit 1 KB");
static_assert(sizeof(ReviewText) <= 8704, "the Review text and index fit 8.5 KB");
static_assert(sizeof(ReviewText) >= 4096, "the Review block is large enough to be allocated in PSRAM");

}  // namespace agentui
