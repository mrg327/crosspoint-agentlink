#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Parts.h"

// Pulse (PLAN 7.1, REFINE.md 6.9): what a book page shows about the agents. A running head over the
// text, as a printed book has one: the head's slim form of Kit II (32 px, a 24 px state glyph, the
// name in FineBold, the title in Fine, the other agents as pips at its right, a hairline under it),
// or the pips alone when nothing waits, finished or failed. Also the rules for when a request is due
// and when a finish is wanted, which the head and the frontlight's glow share. Pure: the reader's
// agentbanner and AgentGlow run it on the device, the tests and previews on the PC.
namespace agentui {

// The daemon's terminal window: a request answered at the PC inside it never shows.
constexpr uint32_t PULSE_DELAY_MS = 2000;
// The running head, from the area's top across the column.
constexpr int PULSE_HEAD_H = HEAD_SLIM_H;
// The band the book keeps clear above its first line for the head (user test: the marks covered it),
// while the marks are on. The head fills it.
constexpr int PULSE_BAND_H = PULSE_HEAD_H;
// The strip a head-only paint shows: the full width, from the top of the screen to this far below
// the area's top (the band and two grid units under it).
constexpr int PULSE_STRIP_H = PULSE_BAND_H + 2 * UNIT;
// Pips in the head: four, then "+n".
constexpr int PULSE_PIPS = SLIM_PIPS;
// What a pip says of an agent: needs you, working, finished, failed. Drawn as its state glyph.
enum class Pip : uint8_t { NeedsYou, Working, Finished, Failed };
// A swipe that sends a done or failed head away may start this far below it (a finger aimed at a
// strip against the panel's edge lands a little low). Taps keep to the head: the page's own start
// under it.
constexpr int PULSE_SWIPE_SLOP = PULSE_HEAD_H;

// ---- The rules.

// Snoozed: snz later than now. Without the daemon's clock (nowUnix 0) a snooze still holds.
bool pulseSnoozed(const agentlink::Session& s, uint32_t nowUnix);

// What the head remembers on the device: finishes tapped or swiped away (Session::finished), gone at
// once and for good, and requests set aside (they keep only their pip; the reader sets none aside
// since a request's head does not go on a swipe, R8).
struct PulseMemory {
  uint32_t dismissed[agentlink::MAX_ATTENTIONS] = {};
  uint32_t hiddenDone[agentlink::MAX_SESSIONS] = {};

  bool isDismissed(uint32_t rid) const;
  bool isHiddenDone(uint32_t finished) const;
  void dismiss(uint32_t rid);
  void hideDone(uint32_t finished);
  // Forgets requests that are gone and finishes no session holds any more.
  void forget(const agentlink::Model& model);
};

// A request is due 2 s after it arrived, unless it is hushed (the user is at its terminal) or its
// session is snoozed. `s` may be null (the session is not held).
bool requestDue(const agentlink::Attention& a, const agentlink::Session* s, uint32_t nowMs, uint32_t nowUnix);
// A finish the head shows: entered done / error while this link was up, not at its terminal
// (hush), not seen on any device, not swiped away here, not snoozed.
bool finishWanted(const agentlink::Session& s, const PulseMemory& memory, uint32_t nowUnix);
// The pip a session shows: needs you (a waiting request), failed or finished and not
// seen, working (starting or working); false for none (idle, ended, seen, snoozed).
bool pipOf(const agentlink::Session& s, bool waiting, uint32_t nowUnix, Pip& out);

// ---- The view.

// What the head shows: nothing (the pips alone, or nothing at all), a request, a finished or a
// failed turn.
enum class BannerKind : uint8_t { None, Request, Done, Error };

struct PulseInputs {
  bool linked = false;
  bool pips = true;  // the marks setting (the Legend's): pips, and the band kept for the head
  uint8_t privacy = 0;
  uint32_t nowMs = 0;
  uint32_t nowUnix = 0;
};

struct PulseView {
  BannerKind kind = BannerKind::None;
  uint32_t rid = 0;       // Request
  uint32_t sid = 0;       // the head's session
  uint32_t finished = 0;  // Done / Error: Session::finished
  bool overlay = false;   // the marks off: no band is kept, the head lies over the page's top
  char name[33] = {};
  // The request's title or question, or the finished turn's summary; empty under privacy meta.
  char title[49] = {};
  // The other agents' pips in Deck order (the head's own agent is left out): the first PULSE_PIPS,
  // and how many there are ("+n" past the fourth).
  Pip pips[PULSE_PIPS] = {};
  uint8_t pipCount = 0;
  // With no head, a needs-you pip shows (a request at its terminal): a tap on the head opens it.
  uint32_t pipRid = 0;
  uint32_t pipSid = 0;
};

// What the page shows now. Updates `memory` (forgets what is gone).
void buildPulseView(const agentlink::Model* model, const PulseInputs& in, PulseMemory& memory, PulseView& out);
// What the page draws, as a hash (the head, the pips).
uint32_t bannerHash(const PulseView& v);
uint32_t pipsHash(const PulseView& v);

// Whether the page takes a new view, and paints its strip for it, from the view's two hashes. The
// pips ride along with the page's next paint; a head that comes, changes or goes paints, at most
// every URGENT_REPAINT_MS with `settle`. `opening`: the page is about to be drawn in full (a book
// opening), so it takes the view and asks for no paint of its own: the head and the
// pips come with that one render.
struct PulseStep {
  bool take = false;    // store the view as the page's
  bool banner = false;  // the head differs from the page's
  bool pips = false;    // the pips differ from the page's
  bool paint = false;   // ask for a strip paint
};
class PulseGate {
 public:
  PulseStep offer(uint32_t banner, uint32_t pips, uint32_t nowMs, bool settle, bool opening);

 private:
  bool taken = false;
  uint32_t shownBanner = 0;
  uint32_t shownPips = 0;
  uint32_t bannerAt = 0;  // nowMs when the head last changed on the page
};

// ---- Layout, touch and drawing.

// The running head in the area: Kit II's slim head across the column, with its glyph and its pips.
// The same boxes whatever it shows.
void layoutPulse(const Box& area, HeadLayout& out);

// A touch on a book page, as the head takes it. Taps hit the head only: from the panel's top edge to
// the head's bottom, across the width; the page's own taps start under it. A swipe that sends a head
// away starts there or up to PULSE_SWIPE_SLOP lower.
enum class PulseGesture : uint8_t { Tap, SwipeUp, SwipeSide };
enum class PulseAct : uint8_t {
  None,     // the page's
  Open,     // Focus on the head's agent (with no head: the needs-you pip's request)
  Dismiss,  // a done or failed head goes (a request's never does)
};
PulseAct pulseTouch(const Box& area, const PulseView& view, PulseGesture gesture, int x, int y);

// The head, or the pips alone at its right, over a page. A head paints its band white first; with the
// marks off (no band kept, `overlay`) it clears the whole strip a head-only paint shows, so it lies
// over the page's top line with a clean edge under it.
void drawPulse(Canvas& canvas, const Box& area, const PulseView& view);

// ---- The glow: frontlight pulses (PLAN 7.1).

enum class GlowPattern : uint8_t {
  None,
  Request,  // two pulses of 150 ms, 150 ms apart
  Finish,   // one pulse of 300 ms
  Tick,     // one pulse of 80 ms: a hold is armed
};
constexpr uint8_t GLOW_OFF = 0;
constexpr uint8_t GLOW_REQUESTS = 1;
constexpr uint8_t GLOW_ALL = 2;  // requests and finishes
constexpr uint32_t GLOW_PULSE_MS = 150;
constexpr uint32_t GLOW_GAP_MS = 150;
constexpr uint32_t GLOW_FINISH_MS = 300;
constexpr uint32_t GLOW_TICK_MS = 80;
constexpr uint8_t GLOW_STEP = 35;        // points the brightness moves while lit
constexpr uint8_t GLOW_STEP_ABOVE = 60;  // above this it is lowered instead
constexpr uint8_t GLOW_DARK = 25;        // the brightness a pulse lights a dark light with

// The frontlight as the glow uses it (lib/hal's HalFrontlight on the reader).
class GlowLight {
 public:
  virtual ~GlowLight() = default;
  virtual bool present() const = 0;
  virtual bool isOn() const = 0;
  virtual uint8_t brightness() const = 0;
  // Stores the brightness; applies it only while lit.
  virtual void setBrightness(uint8_t percent) = 0;
  virtual void setOn(bool on) = 0;
};

// One pattern at a time, stepped by tick(). Never blocks. A pattern asked for while one runs waits
// for it (only the last asked waits). If the light is not as the pulse left it (the user changed
// it), the pulse stops; only a brightness it left is put back.
class GlowPulse {
 public:
  void start(GlowPattern pattern, GlowLight& light, uint32_t nowMs);
  void tick(GlowLight& light, uint32_t nowMs);
  // Ends a running pulse now and puts the light back (on the way to sleep).
  void cancel(GlowLight& light);
  bool active() const { return pattern != GlowPattern::None; }
  // Pulses stopped because the user changed the light, since boot.
  uint32_t interrupted() const { return userStops; }

 private:
  bool lightAsLeft(const GlowLight& light) const;
  void lightUp(GlowLight& light);
  void putBack(GlowLight& light);
  void begin(GlowPattern p, GlowLight& light, uint32_t nowMs);

  GlowPattern pattern = GlowPattern::None;
  GlowPattern queued = GlowPattern::None;
  uint8_t phase = 0;  // even: lit, odd: the gap
  uint8_t phases = 0;
  uint32_t phaseAt = 0;
  bool wasOn = false;
  uint8_t stored = 0;  // the brightness before the pulse
  bool expectOn = false;
  uint8_t expectBrightness = 0;
  uint32_t userStops = 0;
};

struct GlowInputs {
  uint8_t mode = GLOW_REQUESTS;  // the glow setting
  bool linked = false;
  uint8_t alert = 0;  // Link::alertMode(): AL_ALERT_MODE_SILENT switches the glow off
  uint32_t quietUntil = 0;
  uint32_t nowMs = 0;
  uint32_t nowUnix = 0;
};

// Which pattern the model asks for now: Request when a request became due, Finish when a finish
// the head would show came (glow 2, or the session was armed to notify when done). Each request
// and finish asks once; while silent they are taken without a pulse.
class GlowWatch {
 public:
  GlowPattern update(const agentlink::Model* model, const GlowInputs& in);

 private:
  bool pulsed(uint32_t rid) const;
  uint32_t rids[agentlink::MAX_ATTENTIONS] = {};
  uint32_t lastFinish = 0;
};

}  // namespace agentui
