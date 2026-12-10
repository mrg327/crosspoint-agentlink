#if defined(CROSSPOINT_AGENTLINK)
#include "AgentReviewActivity.h"

#include <AgentUi/Tokens.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

using agentlink::Link;
using agentscreens::Box;

namespace {
constexpr int SIDE = 16;
constexpr int SEND_H = 72;
constexpr int GAP = 12;
constexpr int LINE = agentui::W_LINE;
constexpr int RADIUS = agentui::RADIUS;

// `g` centred in `box`, white-on-black while the box itself is drawn inverted (the Send hold armed).
void centred(const GfxRenderer& renderer, const agentglyph::Glyph& g, const Box& box, const bool black = true) {
  agentscreens::drawGlyph(renderer, g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2, black);
}

// The byte offset of each of `lines` (agentscreens::wrapLines() of `text`) within `text`: wrapLines
// only ever breaks at a space, so a greedy walk recovers each row and skips the one byte of space
// it swallowed there. starts[lines.size()] is the offset just past the last row wrapLines produced
// (duplicated from AgentKeysActivity.cpp: both files are mine, but neither owns a shared header).
std::vector<size_t> rowStarts(const std::string& text, const std::vector<std::string>& lines) {
  std::vector<size_t> starts;
  starts.reserve(lines.size() + 1);
  size_t cursor = 0;
  for (const auto& l : lines) {
    const size_t pos = l.empty() ? cursor : text.find(l, cursor);
    const size_t start = pos == std::string::npos ? cursor : pos;  // past a newline or extra spaces
    starts.push_back(start);
    cursor = start + l.size();
    if (cursor < text.size() && text[cursor] == ' ') ++cursor;
  }
  starts.push_back(cursor);
  return starts;
}
}  // namespace

AgentReviewActivity::AgentReviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool answering,
                                         std::string known)
    : Activity("AgentReview", renderer, mappedInput),
      answering(answering),
      dynamic(agentlinksvc::link() && agentlinksvc::link()->kbSelecting()),
      known(std::move(known)) {}

void AgentReviewActivity::onEnter() {
  layout();
  if (!dynamic) text = known;  // below 0.32: all there is to show, static for this screen's life
  dirty = true;
}

void AgentReviewActivity::onExit() {
  if (Link* link = agentlinksvc::link()) link->kbTextRelease();
}

void AgentReviewActivity::layout() {
  const Box area = agentscreens::screenArea(renderer);
  sendBox = {area.x + SIDE, area.y + area.h - SEND_H, area.w - 2 * SIDE, SEND_H};
  const int bodyTop = area.y + agentscreens::HEADER_H + GAP;
  bodyBox = {area.x + SIDE, bodyTop, area.w - 2 * SIDE, sendBox.y - GAP - bodyTop};
}

void AgentReviewActivity::request(const uint32_t newOff) {
  Link* link = agentlinksvc::link();
  const bool asked = link && link->kbText(newOff, page, sizeof(page));
  RenderLock lock(*this);
  off = newOff;
  load = asked ? Load::Waiting : Load::Failed;
  loadErr = agentlink::KB_ERR_NONE;
  dirty = true;
}

void AgentReviewActivity::sendDone(const uint32_t heldMs) {
  if (Link* link = agentlinksvc::link()) sendCmd = link->kbSend(heldMs);
}

void AgentReviewActivity::finishWith(const bool isCancelled) {
  ActivityResult r;
  r.isCancelled = isCancelled;
  setResult(std::move(r));
  finish();
}

void AgentReviewActivity::repaint() {
  dirty = false;
  requestUpdate();
}

AgentReviewActivity::Shown AgentReviewActivity::layoutText() const {
  Shown s;
  const int font = agentscreens::BODY_FONT_ID;
  const int lineH = renderer.getLineHeight(font);
  const int maxVisible = std::max(1, bodyBox.h / lineH);
  s.lines = agentscreens::wrapLines(renderer, font, text, bodyBox.w, 64);
  s.starts = rowStarts(text, s.lines);
  s.shownLines = std::min(static_cast<int>(s.lines.size()), maxVisible);
  return s;
}

int64_t AgentReviewActivity::wordAt(const int x, const int y) const {
  if (!bodyBox.contains(x, y)) return -1;
  const Shown s = layoutText();
  const int font = agentscreens::BODY_FONT_ID;
  const int lineH = renderer.getLineHeight(font);
  for (int i = 0; i < s.shownLines; ++i) {
    const int top = bodyBox.y + i * lineH;
    if (y < top || y >= top + lineH) continue;
    const std::string& row = s.lines[i];
    int wx = bodyBox.x;
    size_t wordStart = 0;
    while (wordStart <= row.size()) {
      size_t wordEnd = row.find(' ', wordStart);
      if (wordEnd == std::string::npos) wordEnd = row.size();
      if (wordEnd > wordStart) {
        const std::string word = row.substr(wordStart, wordEnd - wordStart);
        const int ww = renderer.getTextWidth(font, word.c_str());
        if (x >= wx && x < wx + ww) return static_cast<int64_t>(s.starts[i] + wordStart);
        wx += ww + renderer.getSpaceWidth(font);
      }
      if (wordEnd >= row.size()) break;
      wordStart = wordEnd + 1;
    }
    return -1;  // on this row, but not on a word
  }
  return -1;  // not on any shown row
}

void AgentReviewActivity::loop() {
  Link* link = agentlinksvc::link();
  if (dynamic && link && load == Load::None) request(0);

  if (dynamic && link) {
    const agentlink::KbTextPage& p = link->kbTextPage();
    // The daemon may start the page on a word boundary: its off is where the page really starts.
    if (load == Load::Waiting && p.state == agentlink::KbTextPage::State::Done) {
      RenderLock lock(*this);
      load = Load::Done;
      off = p.off;
      pageLen = p.len;
      pageTl = p.tl;
      text.assign(page, pageLen);
      dirty = true;
    } else if (load == Load::Waiting && p.state == agentlink::KbTextPage::State::Failed) {
      RenderLock lock(*this);
      load = Load::Failed;
      loadErr = p.err;
      dirty = true;
    }
    if (sendCmd && link->lastOutcome().id == sendCmd) {
      sendCmd = 0;
      sent = link->lastOutcome().ok;
    }
  }
  if (sent) {
    finishWith(false);  // the keyboard waits for this the same way it waits for its own Send
    return;
  }
  if (!link) {
    finishWith(true);  // nothing left to send or select
    return;
  }

  if (!hold.active() && !sendCmd && agentscreens::wentBack(mappedInput, backBox)) {
    finishWith(true);
    return;
  }

  // Send/Done: a hold (touch) or the Confirm key (button boards); both share one AgentHold so a
  // touch-hold in progress is never also read as a key press.
  AgentHold::Event ev = hold.pollTouch(
      mappedInput, [this](const int x, const int y) { return sendBox.contains(x, y) ? 0 : -1; },
      [this](int) { return answering ? 0u : static_cast<uint32_t>(agentlink::KB_SEND_HOLD_MS); }, millis());
  if (ev == AgentHold::Event::None) {
    ev = hold.pollKey(mappedInput, 0, answering ? 0 : agentlink::KB_SEND_HOLD_MS, millis());
  }
  if (ev == AgentHold::Event::Down) {
    holdHint = false;
    return;
  }
  if (ev == AgentHold::Event::Armed) {
    if (!AgentHold::armedCue()) repaint();
    return;
  }
  if (ev == AgentHold::Event::Up) {
    if (hold.onTarget()) {
      if (answering || hold.heldMs() >= agentlink::KB_SEND_HOLD_MS) {
        sendDone(answering ? 0 : hold.heldMs());
      } else {
        holdHint = true;
        dirty = true;
      }
    }
    return;
  }
  if (hold.active()) return;  // no paging or word taps mid-hold

  if (dynamic && load == Load::Failed) {
    int x = 0, y = 0;
    if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y) && bodyBox.contains(x, y)) request(off);
    if (dirty) repaint();
    return;
  }
  if (load == Load::Waiting) {  // nothing to page or tap until the page answers
    if (dirty) repaint();
    return;
  }

  // The side keys / a vertical swipe turn the page (as AgentLegendActivity): Down/Right or a swipe
  // towards the start goes back to where this page came from; Up/Left or a swipe the other way
  // turns forward, re-fetching from the first byte this screen did not draw.
  if (dynamic) {
    int step = 0;
    if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::Right)) {
      step = -1;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
               mappedInput.wasReleased(MappedInputManager::Button::Left)) {
      step = 1;
    } else if (mappedInput.hasTouch()) {
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) step = 1;
      if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) step = -1;
    }
    if (step > 0) {
      const Shown s = layoutText();
      const uint32_t drawnLen = static_cast<uint32_t>(s.starts[s.shownLines]);
      if (off + drawnLen < pageTl) {
        if (backCount < MAX_BACK) backStack[backCount++] = off;
        request(off + drawnLen);
      }
      return;
    }
    if (step < 0 && backCount > 0) {
      request(backStack[--backCount]);
      return;
    }
  }

  // A tap on a word (proto 0.32 only: below it, the text is read-only).
  if (dynamic && load == Load::Done) {
    int x = 0, y = 0;
    if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y)) {
      const int64_t hit = wordAt(x, y);
      if (hit >= 0) {
        // The keyboard watches this kb_sel (selBusy()) and shows the selection once it is answered.
        ActivityResult r{IntervalResult{link->kbSel(off + static_cast<uint32_t>(hit))}};
        r.isCancelled = true;
        setResult(std::move(r));
        finish();
        return;
      }
    }
  }

  if (dirty) repaint();
}

void AgentReviewActivity::render(RenderLock&&) {
  renderer.clearScreen();
  backBox = agentscreens::drawHeader(renderer, tr(STR_AGENTS_REVIEW), &agentglyph::keyboard24);

  const int font = agentscreens::BODY_FONT_ID;
  const int lineH = renderer.getLineHeight(font);
  if (dynamic && load == Load::Waiting) {
    const char* loading = tr(STR_LOADING);
    const int w = renderer.getTextWidth(font, loading);
    renderer.drawText(font, bodyBox.x + (bodyBox.w - w) / 2, bodyBox.y + (bodyBox.h - lineH) / 2, loading);
  } else if (dynamic && load == Load::Failed) {
    const agentglyph::Glyph& g = agentglyph::cross32;
    const char* retry = tr(STR_RETRY);
    const int rw = renderer.getTextWidth(font, retry, EpdFontFamily::BOLD);
    const int cx = bodyBox.x + bodyBox.w / 2;
    const int top = bodyBox.y + (bodyBox.h - static_cast<int>(g.size) - 12 - lineH) / 2;
    agentscreens::drawGlyph(renderer, g, cx - static_cast<int>(g.size) / 2, top);
    renderer.drawText(font, cx - rw / 2, top + static_cast<int>(g.size) + 12, retry, true, EpdFontFamily::BOLD);
  } else {
    const Shown s = layoutText();
    for (int i = 0; i < s.shownLines; ++i) {
      renderer.drawText(font, bodyBox.x, bodyBox.y + i * lineH, s.lines[i].c_str());
    }
    if (dynamic) {
      const bool showPrev = backCount > 0;
      const bool showNext = static_cast<uint32_t>(off + s.starts[s.shownLines]) < pageTl;
      agentscreens::drawSideTabs(renderer, showPrev, showNext);
    }
  }

  renderer.drawRoundedRect(sendBox.x, sendBox.y, sendBox.w, sendBox.h, LINE, RADIUS, true);
  const bool armed = hold.armed() && hold.target() == 0;
  if (armed) renderer.fillRect(sendBox.x, sendBox.y, sendBox.w, sendBox.h, true);
  if (holdHint && !hold.active()) {
    const char* hint = tr(STR_AGENTS_HOLD);
    const int w = renderer.getTextWidth(UI_12_FONT_ID, hint, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, sendBox.x + (sendBox.w - w) / 2,
                      sendBox.y + (sendBox.h - renderer.getLineHeight(UI_12_FONT_ID)) / 2, hint, !armed,
                      EpdFontFamily::BOLD);
  } else if (answering) {
    const char* done = tr(STR_AGENTS_DONE);
    const int w = renderer.getTextWidth(UI_12_FONT_ID, done, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, sendBox.x + (sendBox.w - w) / 2,
                      sendBox.y + (sendBox.h - renderer.getLineHeight(UI_12_FONT_ID)) / 2, done, !armed,
                      EpdFontFamily::BOLD);
  } else {
    centred(renderer, agentglyph::send32, sendBox, !armed);
  }
  agentscreens::present(renderer, "review", millis());
}
#endif
