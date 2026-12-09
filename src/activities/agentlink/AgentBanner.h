#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <cstdint>

class GfxRenderer;
class MappedInputManager;

// Pulse over a book page (docs/agentlink/overhaul/PLAN.md 7.1), drawn by lib/AgentUi (Pulse.h).
//
// The request banner: a request still waiting 2 s after it arrived (the daemon's terminal window: one
// answered at the PC inside it never shows), not hushed (the user is at its terminal) and not from a
// snoozed session, gets a white card with a 4 px frame over the top lines: a black tab with a white
// bang, the project, the glyph of what is asked, a "+n" pill when more wait, the open mark. A tap
// opens the request; a swipe left or right that starts on it hides it, leaving its needs-you pip.
// It goes by itself when the request is answered anywhere.
//
// The done banner takes the same slot when no request has it: a 2 px frame (4 px and the error glyph
// for a failed turn), the done glyph, the project and the turn's figures, for a turn that ended while
// this link was up, away from its terminal (no hush), and that no device has acked (seen). The most
// recent finish shows. A tap opens the agent's last message (a failed turn: Focus, with the error's
// text), a sideways swipe or a swipe up hides it; each acks it.
//
// The pips: with no banner, up to six 12 px marks in the top right corner (CMD:ALINK PIPS 0 turns
// them off), one per agent that works, waits or finished unseen, in Deck order. They never ask for a
// repaint: the next page turn draws them. A tap on the corner while a needs-you pip shows opens that
// request.
//
// One state for the whole reader: poll() and touch() run on the main loop, draw() with a page the
// reader paints (the render task).
namespace agentbanner {

// Works out what the page should show; true when the banner differs from what was last drawn, so
// the reader repaints the banner's strip (stripBox(): one fast refresh of the page without its grey
// pass, audit P1-3). The pips are kept current without asking for a repaint. `settle`: the banner
// changes at most every URGENT_REPAINT_MS, like the agent screens' urgent content; false when the
// reader repaints anyway (a swipe, a screen closing over the page) and wants what is current now.
bool poll(bool settle = false);

// A book opens: takes what is current now for its first page, which draws it with that one render
// (no strip paint of its own, H10). Before the reader asks for that render; takes the render lock.
void open();

// The band the banner and the pips draw in (the full width, from the top to below the banner).
struct Strip {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};
Strip stripBox(const GfxRenderer& renderer);

// The band the book keeps clear above its text for the banner and the pips (user test: they covered
// the first line): agentui::PULSE_BAND_H while the marks are on (CMD:ALINK PIPS, the Legend), else 0
// and the banner lies over the top lines as before. A stable setting, so the pages reflow only when
// it is switched.
int band();

// Draws the banner or the pips over the page in the framebuffer.
void draw(const GfxRenderer& renderer);

enum class Touch : uint8_t { None, Open, OpenMessage, Dismissed };
// A tap on the request banner or on the corner with a needs-you pip (Open: the request, its session
// in `sid`), or on the done banner (OpenMessage: the last message of session `sid`, already acked),
// or a sideways swipe that starts on either banner, or a swipe up on a done or failed one (Dismissed:
// the caller repaints). None: the touch is the page's.
Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid);

}  // namespace agentbanner
#endif
