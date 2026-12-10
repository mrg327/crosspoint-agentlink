#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <CrossPointSettings.h>
#include <HalDisplay.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "AgentGlyphs.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

class GfxRenderer;
class MappedInputManager;
namespace agentui {
struct DeckInputs;
}

// Shared by the Agents screens and the reader's request banner. The screens follow the design
// canvas (docs/agentlink/MVP.md, "Reader UI"): glyphs over words, black and white only, touch for
// the small gestures, and the same meaning for the side keys on every Agents screen (previous /
// next item: request, or page of tiles).
namespace agentscreens {

// Folio's one ghost-clearing cadence (docs/agentlink/overhaul/PLAN.md 6.5, audit P1-6): every agent
// screen asks agentlink::wantClean() with the panel's own count of fast refreshes since its last half
// or full one (GfxRenderer counts the book's refreshes too, so a run of fast ones never crosses from
// one to the other uncleaned), a half refresh every N, N being the "Refresh frequency" setting. A
// frame held for HELD_CLEAN_MS is followed by a half refresh, and so is the paint after cleanNext().
HalDisplay::RefreshMode nextRefresh(const GfxRenderer& renderer);

// The next present() is a half refresh (Desk mode ended, the link came back).
void cleanNext();

// True puts a half refresh back on each screen's first paint (present() with `opening`), in case
// fast opens leave ghosts on a panel.
constexpr bool OPEN_CLEAN = false;

// Shows the buffer with nextRefresh() (a half refresh for an opening paint when OPEN_CLEAN) and
// logs `ALINK ui <screen> draw=<ms> mode=fast|half`, the draw time counted from `drawStartedMs`
// (millis() when render() began) to the refresh.
void present(const GfxRenderer& renderer, const char* screen, uint32_t drawStartedMs, bool opening = false);

// An agent screen closes: when its frame was up for HELD_CLEAN_MS or longer, the next refresh of
// whatever shows next (the book's page included) is a half one (GfxRenderer::promoteNextRefresh).
void leaving(const GfxRenderer& renderer);

// The link as the screens show it (agentlink::LinkShown, audit P1-4): lost only once it has been
// down LINK_LOST_AFTER_MS, back at once. Loop task.
bool linkLost();

// The Agents screens keep the reader awake only while a request waits; otherwise the normal
// auto-sleep applies (a button press restarts its timer in the main loop).
inline bool requestWaiting() {
  const agentlink::Link* link = agentlinksvc::link();
  return link && link->model().waitingCount() > 0;
}

// The inputs the Deck and Gauges views take from the link, the transport, the battery and tr():
// everything but the page. Loop task.
void deckInputs(agentui::DeckInputs& in);

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool contains(const int px, const int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

constexpr int HEADER_H = 56;  // Kit II's head (agentui::HEAD_H)

// The screen area clear of the bezel.
Box screenArea(const GfxRenderer& renderer);

// A one-colour glyph mask, ink in black (or white on a black ground).
void drawGlyph(const GfxRenderer& renderer, const agentglyph::Glyph& g, int x, int y, bool black = true);

// The older screens' head, Kit II's head part: back, an optional 24 px glyph, the title in Label and
// the battery. Returns the back mark's touch box.
Box drawHeader(const GfxRenderer& renderer, const char* title, const agentglyph::Glyph* right);

// Back: the Back key, a tap on the header's chevron, or the left-edge swipe.
bool wentBack(const MappedInputManager& input, const Box& backBox);

// `text` cut in the middle to fit `maxWidth` ("crossp…agentlink"), so names sharing a prefix stay
// apart. `keepEnd` keeps about two thirds of the letters from the end ("in…ational"), for words
// that share their start.
std::string middleCut(const GfxRenderer& renderer, int fontId, const char* text, int maxWidth, bool bold,
                      bool keepEnd = false);

// Body text, the reader's default book size (its text boxes and the message pages).
constexpr int BODY_FONT_ID = NOTOSANS_14_FONT_ID;

// `text` wrapped to `width`, its line breaks kept (an empty line for a blank one), at most
// `maxLines` lines.
std::vector<std::string> wrapLines(const GfxRenderer& renderer, int fontId, const std::string& text, int width,
                                   int maxLines);

// The keyboard can type into session `sid` now: the daemon offers keys, the session is there and
// nothing is waiting on it (the daemon refuses typing while a request is open or the agent asks).
bool canType(const agentlink::Link& link, uint32_t sid);

// Diagonal lines over a box: content that is no longer live (link lost).
void drawHatch(const GfxRenderer& renderer, const Box& box);

// Black tabs beside the two side keys: they page here (previous / next). Omit a tab at either end
// of the page range so it doesn't invite a turn that goes nowhere.
void drawSideTabs(const GfxRenderer& renderer, bool showPrev = true, bool showNext = true);

}  // namespace agentscreens
#endif
