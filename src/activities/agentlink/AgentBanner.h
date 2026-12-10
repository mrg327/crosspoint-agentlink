#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <cstdint>

class GfxRenderer;
class MappedInputManager;

// Pulse over a book page (docs/agentlink/overhaul/REFINE.md 6.9), drawn by lib/AgentUi (Pulse.h): a
// running head of 32 px over the text, as a printed book has one.
//
// A request still waiting 2 s after it arrived (the daemon's terminal window: one answered at the PC
// inside it never shows), not hushed (the user is at its terminal) and not from a snoozed session,
// takes the head: the solid disc, the project in Fine bold, the request's title in Fine, a hairline
// under it. A tap opens Focus on it; it does not go on a swipe, only when it is answered anywhere.
//
// A finished or failed turn takes the head when no request has it: the ring with the check or the
// disc with the cross, the project and the turn's summary, for a turn that ended while this link was
// up, away from its terminal (no hush), and that no device has acked (seen). The most recent finish
// shows. A tap opens Focus on the agent (its Now page holds the last message or the error), a swipe up
// or sideways that starts on it sends it away; each acks it.
//
// The pips: up to four 16 px state marks at the head's right and then "+n" (CMD:ALINK PIPS 0, the
// Legend's marks setting, turns them off), one per other agent that works, waits or finished unseen,
// in Deck order. With no head they stand alone, with no rule. They never ask for a repaint: the next
// page turn draws them. A tap on the head while a needs-you pip shows alone opens that request.
//
// One state for the whole reader: poll() and touch() run on the main loop, draw() with a page the
// reader paints (the render task).
namespace agentbanner {

// Works out what the page should show; true when the head differs from what was last drawn, so
// the reader repaints the head's strip (stripBox(): one fast refresh of the page without its grey
// pass, audit P1-3). The pips are kept current without asking for a repaint. `settle`: the banner
// changes at most every URGENT_REPAINT_MS, like the agent screens' urgent content; false when the
// reader repaints anyway (a swipe, a screen closing over the page) and wants what is current now.
bool poll(bool settle = false);

// A book opens: takes what is current now for its first page, which draws it with that one render
// (no strip paint of its own, H10). Before the reader asks for that render; takes the render lock.
void open();

// The strip a head-only paint shows: the full width, from the top to agentui::PULSE_STRIP_H below the
// area's top.
struct Strip {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};
Strip stripBox(const GfxRenderer& renderer);

// The band the book keeps clear above its text for the head (user test: the marks covered the first
// line): agentui::PULSE_BAND_H while the marks are on (CMD:ALINK PIPS, the Legend), else 0 and the
// head lies over the top line when it shows. A stable setting, so the pages reflow only when
// it is switched.
int band();

// Draws the head or the pips over the page in the framebuffer.
void draw(const GfxRenderer& renderer);

// OpenMessage is not returned since R8 (a tap opens Focus, whose Now page holds the last message);
// the reader still handles it.
enum class Touch : uint8_t { None, Open, OpenMessage, Dismissed };
// A tap on the head (Open: Focus on its session, in `sid`; a finished turn is acked), or on the head
// with a needs-you pip alone (Open: that request's session), or a swipe up or sideways that starts on
// a done or failed head (Dismissed: the caller repaints). None: the touch is the page's.
Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid);

}  // namespace agentbanner
#endif
