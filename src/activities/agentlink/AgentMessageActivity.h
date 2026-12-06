#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <string>
#include <vector>

#include "AgentScreens.h"
#include "activities/Activity.h"

// The agent's last message as book pages (design canvas frames 10 and 10b).
//
// On enter it fetches the whole text (cmd detail without a rid, at most 4 KB in 1 KB chunks) and
// waits a moment for it, so a quick link costs one paint; a slow one first shows the preview the
// session already holds, with "…", and repaints once when the text is in. Never per chunk.
// Pages turn with the side keys and a swipe left or right, one refresh each (a half refresh every
// N as the other screens). The last page holds the keyboard button above the page dots. The text
// is agent content: it is never logged.
class AgentMessageActivity final : public Activity {
 public:
  AgentMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

  // Roughly how many pages a message of `bytes` takes here (the card's "1 / N").
  static int estimatePages(const GfxRenderer& renderer, uint32_t bytes);

 private:
  enum class Fetch : uint8_t { Waiting, Done, Failed };

  // Takes the fetched text (or what is known) and lays it out; call under the render lock.
  void take();
  void paginate();
  void paint();
  void openKeys();
  int pageCount() const { return static_cast<int>(pageStarts.size()); }
  bool onLastPage() const { return page == pageCount() - 1; }

  uint32_t sid;
  uint32_t lm = 0;
  Fetch fetch = Fetch::Waiting;
  bool denied = false;  // the daemon withholds the text (privacy meta)
  uint8_t refetches = 0;
  unsigned long enteredAt = 0;
  bool painted = false;
  int paintsUntilHalf = 1;  // the first paint is a half refresh

  // What render() draws.
  std::string repo;
  std::string text;
  bool keys = false;
  std::vector<std::string> lines;
  std::vector<int> pageStarts;  // first line of each page
  int linesPerPage = 1;
  int layoutWidth = 0;
  int page = 0;
  agentscreens::Box keysBox;
  agentscreens::Box backBox;
};
#endif
