#if defined(CROSSPOINT_AGENTLINK)
#include "AgentMessageActivity.h"

#include <AgentLink/Link.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

#include "AgentKeysActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

using agentlink::Link;
using agentscreens::Box;

namespace {
constexpr int SIDE = 26;      // text margin
constexpr int TEXT_GAP = 22;  // header to text
constexpr int DOTS_H = 56;    // the page dots' band at the bottom
constexpr int KEYS_H = 96;    // the keyboard button on the last page
constexpr int KEYS_GAP = 8;
constexpr int MAX_LINES = 600;
// A quick link answers within this: the first paint then shows the whole text, not the preview.
constexpr unsigned long FETCH_WAIT_MS = 700;
constexpr uint8_t MAX_REFETCHES = 2;

const agentlink::Session* sessionOf(const agentlink::Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}

// Where the text goes: under the header, above the dots band.
Box textArea(const GfxRenderer& renderer) {
  const Box area = agentscreens::screenArea(renderer);
  const int top = area.y + agentscreens::HEADER_H + TEXT_GAP;
  return Box{area.x + SIDE, top, area.w - 2 * SIDE, area.y + area.h - DOTS_H - top};
}
}  // namespace

AgentMessageActivity::AgentMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t sid)
    : Activity("AgentMessage", renderer, mappedInput), sid(sid) {}

int AgentMessageActivity::estimatePages(const GfxRenderer& renderer, const uint32_t bytes) {
  if (bytes == 0) return 1;
  const Box t = textArea(renderer);
  const int lineH = std::max(1, renderer.getLineHeight(agentscreens::BODY_FONT_ID));
  static const char* SAMPLE = "the quick brown fox jumps over the lazy dog";
  const int sampleW = std::max(1, renderer.getTextWidth(agentscreens::BODY_FONT_ID, SAMPLE));
  const int perLine = std::max(1, t.w * static_cast<int>(strlen(SAMPLE)) / sampleW);
  // Wrapping and paragraph ends leave about a sixth of each line empty.
  const int perPage = std::max(1, perLine * (t.h / lineH) * 5 / 6);
  return std::max(1, static_cast<int>((bytes + perPage - 1) / perPage));
}

void AgentMessageActivity::onEnter() {
  Activity::onEnter();
  enteredAt = millis();
  Link* link = agentlinksvc::link();
  if (link) {
    if (const agentlink::Session* s = sessionOf(link->model(), sid)) lm = s->lm;
    if (lm) link->fetchLastMessage(sid);
  }
  {
    RenderLock lock(*this);
    take();
  }
  // Painted from loop(): once the text is in, or after FETCH_WAIT_MS with the preview.
}

void AgentMessageActivity::take() {
  const Link* link = agentlinksvc::link();
  if (!link) return;
  const agentlink::Session* s = sessionOf(link->model(), sid);
  repo = s && s->repo[0] ? s->repo : tr(STR_AGENTS);
  const bool k = agentscreens::canType(*link, sid);
  if (k != keys) layoutWidth = 0;
  keys = k;
  const agentlink::Detail& d = link->detail();
  std::string next;
  if (fetch == Fetch::Done) {
    // The fetched text stays ours after the link's buffer moves on (the keyboard, a new fetch).
    next = d.isLastMessage(sid, lm) && d.done ? std::string(d.text) : text;
  } else if (fetch == Fetch::Failed) {
    // Denied (privacy meta): nothing to show but the glyph. Otherwise what the session holds.
    if (!denied && s) next = s->lp;
  } else {
    // Still coming: the preview, marked unfinished.
    if (s) next = s->lp;
    if (!next.empty()) next += " \xE2\x80\xA6";
  }
  if (next != text) {
    text = std::move(next);
    layoutWidth = 0;
  }
  paginate();
}

void AgentMessageActivity::paginate() {
  const Box t = textArea(renderer);
  if (t.w == layoutWidth) return;
  layoutWidth = t.w;
  const int lineH = std::max(1, renderer.getLineHeight(agentscreens::BODY_FONT_ID));
  linesPerPage = std::max(1, t.h / lineH);
  lines = agentscreens::wrapLines(renderer, agentscreens::BODY_FONT_ID, text, t.w, MAX_LINES);
  // Trailing blank lines would only make an empty page.
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  // Full pages; the last also holds the keyboard button, so it takes fewer lines (and may hold
  // the button alone).
  const int lastCap = keys ? std::max(0, (t.h - KEYS_H - KEYS_GAP) / lineH) : linesPerPage;
  pageStarts.clear();
  const int n = static_cast<int>(lines.size());
  int start = 0;
  while (true) {
    pageStarts.push_back(start);
    const int left = n - start;
    if (left <= lastCap) break;  // the rest fits, with the button when there is one
    if (left <= linesPerPage) {  // fits only without the button: it gets a page of its own
      pageStarts.push_back(n);
      break;
    }
    start += linesPerPage;
  }
  page = std::min(page, pageCount() - 1);
}

void AgentMessageActivity::paint() {
  painted = true;
  requestUpdate();
}

void AgentMessageActivity::openKeys() {
  auto screen = makeUniqueNoThrow<AgentKeysActivity>(renderer, mappedInput, sid);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: keyboard screen (%u bytes)", static_cast<unsigned>(sizeof(AgentKeysActivity)));
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult& r) {
    // Sent: back to the session, as from the keyboard there. Otherwise this page again.
    if (!r.isCancelled) {
      finish();
      return;
    }
    RenderLock lock(*this);
    take();
  });
}

void AgentMessageActivity::loop() {
  Link* link = agentlinksvc::link();
  if (!link) {
    finish();
    return;
  }
  // The fetch ended, or a re-handshake dropped it (ask again, a couple of times).
  if (fetch == Fetch::Waiting) {
    const agentlink::Detail& d = link->detail();
    const bool ours = lm != 0 && d.isLastMessage(sid, lm);
    if (ours && d.done) {
      fetch = Fetch::Done;
    } else if (ours && d.failed) {
      fetch = Fetch::Failed;
      denied = d.err == AL_RESULT_ERR_DENIED;
    } else if (!ours && link->state() == agentlink::LinkState::Linked) {
      if (const agentlink::Session* s = sessionOf(link->model(), sid)) lm = s->lm;
      if (lm && refetches < MAX_REFETCHES && link->fetchLastMessage(sid)) {
        ++refetches;
      } else {
        fetch = Fetch::Failed;
      }
    }
    if (fetch != Fetch::Waiting) {
      const std::string before = text;
      {
        RenderLock lock(*this);
        take();
      }
      // Sizes only: the text is agent content.
      LOG_INF("ALINK", "message sid %u: %s, %u bytes, %d pages", static_cast<unsigned>(sid),
              fetch == Fetch::Done ? "in" : "not fetched", static_cast<unsigned>(text.size()), pageCount());
      // Repaint only if the panel shows something else by now (the preview).
      if (painted && before != text) paint();
    }
  }
  if (!painted && (fetch != Fetch::Waiting || millis() - enteredAt >= FETCH_WAIT_MS)) paint();

  if (agentscreens::wentBack(mappedInput, backBox)) {
    finish();
    return;
  }

  int step = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    step = 1;
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
             mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    step = -1;
  } else if (mappedInput.hasTouch()) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left) step = 1;
    if (swipe == MappedInputManager::SwipeDir::Right) step = -1;
  }
  if (step != 0) {
    const int to = std::clamp(page + step, 0, pageCount() - 1);
    if (to != page) {
      page = to;
      paint();
    }
    return;
  }

  if (!keys || !onLastPage() || !painted) return;
  int x = 0, y = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y) && keysBox.contains(x, y))) {
    openKeys();
  }
}

void AgentMessageActivity::render(RenderLock&&) {
  paginate();  // orientation may have changed
  const Box area = agentscreens::screenArea(renderer);
  const Box t = textArea(renderer);
  renderer.clearScreen();
  backBox = agentscreens::drawHeader(renderer, repo.c_str(), &agentglyph::bubble28);

  const int lineH = renderer.getLineHeight(agentscreens::BODY_FONT_ID);
  const int first = pageStarts.empty() ? 0 : pageStarts[page];
  const int end = page + 1 < pageCount() ? pageStarts[page + 1] : static_cast<int>(lines.size());
  int y = t.y;
  for (int i = first; i < end; ++i) {
    renderer.drawText(agentscreens::BODY_FONT_ID, t.x, y, lines[i].c_str());
    y += lineH;
  }
  if (lines.empty()) {
    // No text to show (privacy meta, or none came): the bubble alone.
    agentscreens::drawGlyph(renderer, agentglyph::bubble30, area.x + (area.w - 30) / 2, t.y + (t.h - 30) / 2);
  }

  keysBox = Box{};
  if (keys && onLastPage()) {
    keysBox = Box{area.x + 16, area.y + area.h - DOTS_H - KEYS_H, area.w - 32, KEYS_H};
    renderer.fillRoundedRect(keysBox.x, keysBox.y, keysBox.w, keysBox.h, 12, Color::Black);
    agentscreens::drawGlyph(renderer, agentglyph::keyboard44, keysBox.x + (keysBox.w - 44) / 2,
                            keysBox.y + (KEYS_H - 44) / 2, false);
  }
  agentscreens::drawPageDots(renderer, page, pageCount(), area.y + area.h - DOTS_H / 2);
  if (pageCount() > 1) agentscreens::drawSideTabs(renderer);
  renderer.displayBuffer(agentscreens::nextRefresh(paintsUntilHalf));
}
#endif
