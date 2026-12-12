#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Repaint.h>
#include <AgentUi/Review.h>

#include <memory>

#include "AgentHold.h"
#include "AgentScreens.h"
#include "activities/Activity.h"

// Review (docs/agentlink/overhaul/PLAN.md 7.9): one text paged full screen, drawn by lib/AgentUi
// (Review.h). A request's review body (a diff or a plan, cmd review), else its full text (cmd
// detail), or a session's last message (cmd detail without a rid).
//
// On enter it fetches the text once, whole (at most 4 KB), and waits up to FETCH_WAIT_MS for it, so a
// quick link costs one paint; a slower one first paints the head and an hourglass on the foot line and
// repaints once when the text is in. The text and its line index live in one block (ReviewText, over
// 4 KB, so it is allocated in PSRAM), freed on exit; paging needs no link. Pages turn with the side
// keys, a sideways swipe, or a tap on the right two thirds (next) or the left third (previous).
//
// The last page of a request holds Deny (the left cell) and Allow (hold 1 s, the right cell), in the
// Focus bar's boxes; an accepted answer closes the screen. If the request clears while it is read
// (answered on the PC, or its window ran out) the cells go, the foot line shows the monitor with a
// check and the text stays. The last page of a message holds Type (when the session takes typing) and
// On PC. No press lands for TOUCH_SETTLE_MS after a paint that changed the page or the cells. It
// repaints by itself only for the text arriving, the request clearing and the countdown's step. The
// text is agent content: it is never logged.
class AgentMessageActivity final : public Activity {
 public:
  // Session `sid`'s last message (the done banner, the message card).
  AgentMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid);
  // Request `rid` of session `sid`: its review body when it has one, else its full text.
  AgentMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid, uint32_t rid);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  // As every Agents screen: awake while a request waits, else the normal auto-sleep.
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

  // A quick link answers within this: the first paint then shows the text.
  static constexpr unsigned long FETCH_WAIT_MS = 700;

 private:
  enum class Fetch : uint8_t { Waiting, Done, Failed };
  enum class Asked : uint8_t { None, Review, Detail, Message };

  // Sends the fetch for what this screen shows (or takes the request's own text when it is whole).
  void startFetch();
  // The link's detail is the answer to our fetch.
  bool ours() const;
  // Follows the fetch: done, failed (a fallback), or dropped by a re-handshake (asks again).
  void pollFetch();
  // The fetched text or the fallback into the block, indexed and paged. Takes the render lock.
  void take(const char* text, size_t len, agentui::ReviewKind kind);
  void takeFallback();
  // Lays out for the view as it is and pages the index; under the render lock.
  void relayout();
  // The view's live fields from the link: the window's seconds, cleared, lost, keys, battery.
  void refreshLive();
  // Paints what the view holds now.
  void show();
  void turnTo(int page);
  // The button `hit` was released on after `heldMs`.
  void act(agentui::ReviewHit hit, uint32_t heldMs);
  void openKeys();
  int buttonAt(int x, int y) const;

  uint32_t sid;
  uint32_t rid;
  uint32_t lm = 0;
  Fetch fetch = Fetch::Waiting;
  Asked asked = Asked::None;
  bool denied = false;  // the daemon withholds the text (privacy meta)
  // While a request counts down, how often to look at its time left (paints only a new step).
  static constexpr unsigned long COUNTDOWN_CHECK_MS = 5000;
  unsigned long countdownCheckedAt = 0;
  uint8_t refetches = 0;
  unsigned long enteredAt = 0;
  bool painted = false;
  bool presented = false;                                    // render task: the first paint is drawn
  agentui::ReviewButton sent = agentui::ReviewButton::None;  // the answer in flight
  bool answered = false;  // our answer was accepted: the request's clear closes the screen
  uint32_t pendingCmd = 0;
  unsigned long foldUntil = 0;  // a command's result is awaited until then before painting
  agentlink::RepaintGate gate;
  // The buttons take no touch until the paint that shows them is on the panel and settled (a
  // second tap meant to turn the page must not land on Deny).
  agentlink::TouchGuard guard;
  uint32_t shownFace = 0;  // the page and the buttons' state last painted (show())
  AgentHold hold;

  std::unique_ptr<agentui::ReviewText> body;  // the text and its index, one block (PSRAM)
  agentui::ReviewView view;
  agentui::ReviewLayout layout;
};

// PLAN 11.2: an activity object within 6 KB (the text is in its own block).
static_assert(sizeof(agentui::ReviewView) + sizeof(agentui::ReviewLayout) + 256 <= 6144, "Review fits 6 KB");
#endif
