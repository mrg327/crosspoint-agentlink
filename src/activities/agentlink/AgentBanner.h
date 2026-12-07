#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <cstdint>

class GfxRenderer;
class MappedInputManager;

// The banners over a book page (design canvas frames 1 and 1c). A request still waiting 2 s after it
// arrived (the daemon's terminal window: one answered at the PC inside it never shows) gets a black
// banner over the top lines: the "needs you" disc, the project and a chevron. A tap on it opens the
// request; a swipe left or right that starts on it hides it, leaving a dot in the top right corner
// while the request waits. It goes by itself when the request is answered anywhere.
//
// The done banner takes the same slot when no request has it: white with a black border, the done
// (or error) glyph, the project and the chevron, for a turn that ended while this link was up, away
// from its terminal (no hush), and that no device has acked (seen). The most recent finish shows. A
// tap opens the agent's last message, a sideways swipe hides it; both ack it, so it is seen
// everywhere, and leave no dot. It goes by itself on seen, on a new turn, or when the session ends.
//
// One state for the whole reader: poll() and touch() run on the main loop, draw() with a page the
// reader paints (the render task).
namespace agentbanner {

// Works out what the page should show; true when that differs from what was last drawn, so the
// reader repaints its page (one fast refresh: only the banner's pixels change).
bool poll();

// Draws the banner or the dot over the page in the framebuffer.
void draw(const GfxRenderer& renderer);

enum class Touch : uint8_t { None, Open, OpenMessage, Dismissed };
// A tap on the request banner (Open: the request, its session in `sid`) or on the done banner
// (OpenMessage: the last message of session `sid`, already acked), or a sideways swipe that starts
// on either (Dismissed: the caller repaints). None: the touch is the page's.
Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid);

}  // namespace agentbanner
#endif
