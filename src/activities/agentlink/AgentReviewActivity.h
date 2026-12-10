#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>

#include <cstdint>
#include <string>
#include <vector>

#include "AgentHold.h"
#include "AgentScreens.h"
#include "activities/Activity.h"

// Holding the text box in AgentKeysActivity opens this full-screen read of the whole composition,
// under the header "Read it all"; the keyboard stays open underneath it.
//
// From a daemon with proto 0.32 (kbSelecting()), the composition is fetched here a page at a time
// (kb_text, <= KB_TEXT_MAX bytes); a page is shown from its first byte, wrapped to the body box,
// and only as many wrapped lines as fit are drawn. The side keys (or a vertical swipe, as the
// other agent screens use) turn the page: Next re-fetches from the first byte this screen did not
// draw (simplest correct scheme: a page whose whole fetch fit on screen just advances to the next
// fetch, one whose tail did not re-fetches from where drawing stopped, trading a little re-fetched
// text for one paging rule). Back-a-page returns to an offset already shown, kept on a small
// stack. A tap on a word sends kb_sel for its absolute byte offset and this screen finishes (back
// to the keyboard, which then shows the selection); this never races the device's own strokes/
// picks/dels/replies, since none of those can be in flight here (the keyboard is not polling
// touches while this screen is up).
//
// Below 0.32 (or kb_text's own first fetch never starts), the keyboard's already-known composed
// text is shown statically: no paging, no word taps, just what fits.
//
// Send/Done at the bottom (AgentHold, the keyboard's own hold-hint pattern): held
// agentlink::KB_SEND_HOLD_MS normally, a bare tap in an answer keyboard (kbSend 0). Either way this
// screen waits for the result itself and only then finishes back to the keyboard (isCancelled
// false), which closes on an accepted answer-mode Done or otherwise behaves exactly as after its
// own Send. Back finishes with isCancelled true: no changes.
class AgentReviewActivity final : public Activity {
 public:
  AgentReviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool answering, std::string known);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

 private:
  enum class Load : uint8_t { None, Waiting, Done, Failed };
  // Offsets turned forward from, to come back to; capped so a very long read only loses the
  // ability to step back past this many pages, never memory.
  static constexpr size_t MAX_BACK = 32;

  struct Shown {
    std::vector<std::string> lines;
    std::vector<size_t> starts;  // rowStarts(text, lines): each line's byte offset in `text`
    int shownLines = 0;          // how many of `lines`, top-down, fit the body box
  };

  void layout();  // the header/body/Send boxes: fixed for this screen's life
  bool paged() const { return dynamic; }
  void request(uint32_t newOff);
  // heldMs 0 in an answer keyboard (Done, no hold); the real hold time otherwise.
  void sendDone(uint32_t heldMs);
  void finishWith(bool isCancelled);
  Shown layoutText() const;
  // The word at (x, y) in the body box: its byte offset in `text`, or -1 (not on a word, or the
  // touch wasn't on a shown line).
  int64_t wordAt(int x, int y) const;
  void repaint();

  bool answering;
  bool dynamic;       // kbSelecting(): pages are fetched here, rather than showing `known` once
  std::string known;  // below 0.32: all there is to show, passed in by the keyboard
  std::string text;   // what layoutText()/wordAt() show: `known`, or the latest fetched page

  uint32_t off = 0;  // the page being shown or loaded, its first byte in the composition
  Load load = Load::None;
  uint8_t loadErr = agentlink::KB_ERR_NONE;
  uint32_t backStack[MAX_BACK] = {};
  uint8_t backCount = 0;
  uint32_t pageLen = 0;
  uint32_t pageTl = 0;
  // kb_text's own buffer (<= 1 KB): this activity is heap-allocated (makeUniqueNoThrow by the
  // keyboard), so this does not grow the activity manager's own stack/static footprint.
  char page[agentlink::KB_TEXT_MAX + 1] = {};

  uint32_t sendCmd = 0;
  bool sent = false;
  bool holdHint = false;  // Send/Done let go before the hold time: a brief "Hold" cue

  AgentHold hold;
  agentscreens::Box backBox;
  agentscreens::Box sendBox;
  agentscreens::Box bodyBox;
  bool dirty = true;  // onEnter()'s first paint, and whenever loop() changes what render() shows
};
#endif
