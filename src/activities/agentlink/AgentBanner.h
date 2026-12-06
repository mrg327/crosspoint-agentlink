#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <cstdint>

class GfxRenderer;
class MappedInputManager;

// The request banner over a book page (design canvas frames 1 and 1c). A request still waiting
// 2 s after it arrived (the daemon's terminal window: one answered at the PC inside it never shows)
// gets a black banner over the top lines: the "needs you" disc, the project and a chevron. A tap on
// it opens the request; a swipe left or right that starts on it hides it, leaving a dot in the top
// right corner while the request waits. It goes by itself when the request is answered anywhere.
//
// One state for the whole reader: poll() and touch() run on the main loop, draw() with a page the
// reader paints (the render task).
namespace agentbanner {

// Works out what the page should show; true when that differs from what was last drawn, so the
// reader repaints its page (one fast refresh: only the banner's pixels change).
bool poll();

// Draws the banner or the dot over the page in the framebuffer.
void draw(const GfxRenderer& renderer);

enum class Touch : uint8_t { None, Open, Dismissed };
// A tap on the banner (Open, with the session in `sid`) or a sideways swipe that starts on it
// (Dismissed: the caller repaints). None: the touch is the page's.
Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid);

}  // namespace agentbanner
#endif
