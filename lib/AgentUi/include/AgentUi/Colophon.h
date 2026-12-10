#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Glyphs.h"

// Folio's two fun features (docs/agentlink/overhaul/FUN.md). Blot: a drop of ink whose face shows how
// the agents are doing. The Colophon (REFINE.md 6.11): the day's closing page, drawn as the sleep
// screen in the three type sizes: a 24-hour dial with one spoke for each hour a turn finished in and
// Blot asleep in its hub with his age under him, the day's counts and figures, and the last seven days
// as seven pips. Neither paints by itself: both are drawn on a refresh that happens anyway.
namespace agentui {

// ---- Blot II (FUN.md, REFINE.md 5.4): a body for his age, a face for his mood drawn in white over
// it, and his mood's state glyph at his upper left. v2::drawPet (Parts.h) draws the three layers.
enum class Mood : uint8_t { Asleep, Happy, Busy, Alert, Sad };
constexpr int BLOT = 96;
constexpr int BLOT_FACE_X = 24;  // the 48 px face's place in his box
constexpr int BLOT_FACE_Y = 40;
constexpr int BLOT_MARK_AT = 2;  // the 24 px mark's place in his box, from its top left
// His age is the count of days on which a turn finished (NVS "alink", key "age"). Stage 1, a
// droplet, below PET_STAGE2_DAYS; stage 2, Blot, below PET_STAGE3_DAYS; stage 3, Blot with a curl
// and a drop, from then on.
constexpr uint16_t PET_STAGE2_DAYS = 7;
constexpr uint16_t PET_STAGE3_DAYS = 30;
uint8_t petStage(uint16_t ageDays);
const agentglyph::Glyph& petBody(uint8_t stage);
// The face of a mood; `waking`: the waking face (one eye open, a yawn) instead.
const agentglyph::Glyph& petFace(Mood mood, bool waking);
// The mark of a mood: the 24 px state glyph every other screen draws for it. Null asleep.
const agentglyph::Glyph* petMark(Mood mood);
// What the pet shows beside the model's mood: his stage and the two touches of FUN.md, flags in RAM
// that the paint showing them clears. Never in a hash: none of it asks for a paint.
struct PetTouch {
  uint8_t stage = 2;
  bool waking = false;  // the first paint of Home after the reader woke
  bool thanks = false;  // an answer was sent from the reader
};
// The mood he shows: happy for thanks, unless a request waits or a turn failed. A touch never hides
// either of those.
Mood petMood(Mood mood, const PetTouch& touch);
// He shows the waking face: the flag is set and nothing waits or failed.
bool petWaking(Mood mood, const PetTouch& touch);
// The most pressing thing in the model: a request or a question waits (Alert), a turn failed (Sad),
// an agent works (Busy), one finished (Happy), nothing (Asleep).
Mood moodOf(const agentlink::Model& model);

// ---- The day's ledger: what the reader saw finish today. Plain data, kept whole in NVS.
constexpr uint8_t LEDGER_VERSION = 1;
constexpr size_t LEDGER_RING = 16;
struct DayLedger {
  uint8_t version = LEDGER_VERSION;
  uint8_t ringAt = 0;               // where the next finish goes in `ring`
  uint8_t figs = 0;                 // agentlink::TURN_* bits: the figures some finish today carried
  uint8_t reserved = 0;             // keeps the layout free of padding
  uint16_t figured = 0;             // bit i: ring[i]'s figures are in the sums
  uint16_t carry = 0;               // days of the current run that left `days`
  uint32_t day = 0;                 // the local day (days since 1970) the sums are for; 0 = none yet
  uint32_t days = 0;                // bit n: a turn finished n days ago (bit 0 = today)
  uint16_t done = 0;                // turns finished today
  uint16_t failed = 0;              // turns that ended in an error today
  uint32_t files = 0;               // files changed
  uint32_t added = 0;               // lines added
  uint32_t removed = 0;             // lines removed
  uint32_t seconds = 0;             // the agents' working time
  uint8_t hours[24] = {};           // per local hour: finished in the low nibble, failed in the high
  uint32_t ring[LEDGER_RING] = {};  // the finishes already counted (0 = empty)
};
static_assert(sizeof(DayLedger) == 124, "the ledger is stored as it is: no padding, no growth by accident");

// The local day of `unixSeconds`; 0 for 0.
uint32_t localDay(uint32_t unixSeconds, int offsetMinutes);
// Moves the ledger to the day of `nowUnix`: the sums start again and `days` shifts. Nothing with
// nowUnix = 0 or a clock that went back. True when it changed.
bool ledgerRoll(DayLedger& ledger, uint32_t nowUnix, int offsetMinutes);
// Counts a session that sits finished, once per finish (its sid and the time it finished), into the
// hour it finished in. A finish of an earlier day only marks that day. The turn's figures are added
// when they are there, on this call or a later one. True when the ledger changed.
bool ledgerNote(DayLedger& ledger, const agentlink::Session& session, int offsetMinutes);
// Rolls, then notes every session. True when the ledger changed.
bool ledgerScan(DayLedger& ledger, const agentlink::Model& model, uint32_t nowUnix, int offsetMinutes);
// Days in a row with a finished turn, today included; a day not over yet does not break the run.
uint32_t ledgerStreak(const DayLedger& ledger);
// A turn finished on the ledger's day: when the ledger rolls on from it, Blot's age grows by one.
bool ledgerDayCounts(const DayLedger& ledger);

// ---- The Colophon.
constexpr int COLOPHON_DAYS = 7;
constexpr uint16_t NO_MINUTE = 0xFFFF;
constexpr int DIAL_HUB_R = 78;      // the ring Blot sits in
constexpr int DIAL_SPOKE_R = 92;    // where a spoke starts
constexpr int DIAL_SPOKE_MIN = 22;  // one turn
constexpr int DIAL_SPOKE_STEP = 15;
constexpr int DIAL_SPOKE_TURNS = 6;  // a spoke grows up to this many turns
constexpr int DIAL_R = DIAL_SPOKE_R + DIAL_SPOKE_MIN + (DIAL_SPOKE_TURNS - 1) * DIAL_SPOKE_STEP + 8;

struct ColophonView {
  uint16_t age = 0;               // Blot's age in days ("day 12" under him; none for 0)
  const char* dayWord = nullptr;  // from tr(): "day"
  uint16_t minute = NO_MINUTE;    // the local minute of the day the page was made at
  uint8_t hours[24] = {};
  uint8_t figs = 0;
  uint16_t done = 0;
  uint16_t failed = 0;
  uint32_t files = 0;
  uint32_t added = 0;
  uint32_t removed = 0;
  uint32_t seconds = 0;
  uint8_t days = 0;  // bit n: n days ago, for COLOPHON_DAYS days
  uint32_t streak = 0;
};

struct ColophonLayout {
  Box dial;     // the square the dial is drawn in; Blot asleep in its hub, his age under him
  Box counts;   // finished and failed turns: a 32 px state glyph and a figure in Read each
  Box figures;  // the day's tags: a 24 px glyph and a Fine figure each
  Box week;     // the last seven days as pips, and the run in Label
};

// Blot's box in the dial's hub, and the line of his age under him.
Box colophonPet(const ColophonLayout& layout);
Box colophonAge(const ColophonLayout& layout);

// He sleeps on the Colophon whatever the agents do (REFINE.md 5.3): his body is his age's.
void buildColophon(ColophonView& view, const DayLedger& ledger, uint32_t nowUnix, int offsetMinutes, uint16_t ageDays);
void layoutColophon(const Box& area, ColophonLayout& out);
void drawColophon(Canvas& canvas, const ColophonLayout& layout, const ColophonView& view);
// Whether the Colophon has a day to show: the ledger is for the day of `nowUnix` and a turn finished
// in it, or agents are there now (`live`).
bool colophonDue(const DayLedger& ledger, uint32_t nowUnix, int offsetMinutes, bool live);

}  // namespace agentui
