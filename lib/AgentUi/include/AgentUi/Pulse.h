#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Kit.h"

// Pulse (PLAN 7.1): what a book page shows about the agents. The pips in the top right corner, the
// banner over the top lines in its three looks, and the rules for when a request is due and when a
// finish is wanted, which the banner and the frontlight's glow share. Pure: the reader's
// agentbanner and AgentGlow run it on the device, the tests and previews on the PC.
namespace agentui {

// The daemon's terminal window: a request answered at the PC inside it never shows.
constexpr uint32_t PULSE_DELAY_MS = 2000;
// The band the book keeps clear above its first line for the banner and the pips (user test: they
// covered it). The banner is {x + 12, y + 2, w - 24, PULSE_BANNER_H} inside it, the pips mid-height
// at its right.
constexpr int PULSE_BANNER_H = 48;
constexpr int BANNER_INSET_X = 12;
constexpr int BANNER_INSET_Y = 2;
constexpr int PULSE_BAND_H = BANNER_INSET_Y + PULSE_BANNER_H + 2;
constexpr int BANNER_TAB_W = 44;  // the request banner's black tab
// The pips' row: its right edge and top inside the screen area, centred in the band.
constexpr int PIPS_INSET_X = 10;
constexpr int PIPS_INSET_Y = BANNER_INSET_Y + (PULSE_BANNER_H - 12) / 2;
constexpr int PIPS_PATCH = 4;  // the white patch under the row, this much larger on every side

// ---- The rules.

// Snoozed: snz later than now. Without the daemon's clock (nowUnix 0) a snooze still holds.
bool pulseSnoozed(const agentlink::Session& s, uint32_t nowUnix);

// What the banner remembers on the device: requests swiped away (they keep only their pip) and
// finishes tapped or swiped away (Session::finished), gone at once and for good.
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
// A finish the done banner shows: entered done / error while this link was up, not at its terminal
// (hush), not seen on any device, not swiped away here, not snoozed.
bool finishWanted(const agentlink::Session& s, const PulseMemory& memory, uint32_t nowUnix);
// The mark a session shows in the corner: needs you (a waiting request), failed or finished and not
// seen, working (starting or working); false for none (idle, ended, seen, snoozed).
bool pipOf(const agentlink::Session& s, bool waiting, uint32_t nowUnix, Pip& out);

// ---- The view.

enum class BannerKind : uint8_t { None, Request, Done, Error };

struct PulseInputs {
  bool linked = false;
  bool pips = true;  // the pips setting
  uint8_t privacy = 0;
  uint32_t nowMs = 0;
  uint32_t nowUnix = 0;
};

struct PulseView {
  BannerKind kind = BannerKind::None;
  uint32_t rid = 0;       // Request
  uint32_t sid = 0;       // the banner's session
  uint32_t finished = 0;  // Done / Error: Session::finished
  uint8_t ask = 0;        // Request: the call kind asked for (KIND_ASK for a question)
  uint8_t more = 0;       // Request: other requests waiting ("+n")
  TurnChips turn;         // Done / Error: the turn's figures
  char name[33] = {};
  char error[49] = {};  // Error: the start of the error's text (proto 0.31), shown in place of the figures
  // The pips, right to left in Deck order; the sixth is a plus when more than six agents show one.
  Pip pips[MAX_PIPS] = {};
  uint8_t pipCount = 0;
  // A needs-you pip shows: a tap on the corner opens this request.
  uint32_t pipRid = 0;
  uint32_t pipSid = 0;
};

// What the page shows now. Updates `memory` (forgets what is gone).
void buildPulseView(const agentlink::Model* model, const PulseInputs& in, PulseMemory& memory, PulseView& out);
// What the page draws, as a hash (the banner, the pips).
uint32_t bannerHash(const PulseView& v);
uint32_t pipsHash(const PulseView& v);

// Whether the page takes a new view, and paints its banner strip for it, from the view's two hashes.
// The pips ride along with the page's next paint; a banner change paints, at most every
// URGENT_REPAINT_MS with `settle`. `opening`: the page is about to be drawn in full (a book
// opening), so it takes the view and asks for no paint of its own: the banner and the pips come with
// that one render.
struct PulseStep {
  bool take = false;    // store the view as the page's
  bool banner = false;  // the banner differs from the page's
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
  uint32_t bannerAt = 0;  // nowMs when the banner last changed on the page
};

// ---- Layout and drawing.

// The banner's box in the screen area.
// The band a banner or the pips can change: the full width from the top of the screen to below the
// banner. A banner-only paint shows this band alone (audit P1-3).
constexpr int BANNER_STRIP_H = PULSE_BAND_H + 12;
Box bannerBox(const Box& area);
// The pips' row (`count` marks, right-aligned) and the corner a tap on a needs-you mark takes:
// at least TOUCH_MIN on each side, from the area's top right corner.
Box pipsBox(const Box& area, int count);
Box pipsCorner(const Box& area, int count);

// The banner, or the pips on their patch, over a page.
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
// the banner would show came (glow 2, or the session was armed to notify when done). Each request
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
