#if defined(CROSSPOINT_AGENTLINK)
#include "AgentDetailActivity.h"

#include <AgentLink/Link.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "AgentKeysActivity.h"
#include "AgentMessageActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

using agentlink::Attention;
using agentlink::Link;
using agentscreens::Box;

namespace {
constexpr int BODY_FONT = UI_12_FONT_ID;
constexpr int MARGIN = 24;
constexpr int BIG_H = 96;
constexpr int SMALL_H = 72;
constexpr int ROW_H = 60;
constexpr int BUTTON_GAP = 12;
constexpr int FEEDBACK_H = 28;
constexpr int STEP_TILE = 96;
constexpr int SMALL_TILE = 72;  // beside the last message
constexpr int CARD_H = 300;
constexpr int CARD_PAD = 18;
constexpr int MAX_LINES = 400;

const agentlink::Session* sessionOf(const agentlink::Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}
}  // namespace

AgentDetailActivity::AgentDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t sid,
                                         const bool requestOnly)
    : Activity("AgentDetail", renderer, mappedInput), sid(sid), requestOnly(requestOnly) {}

bool AgentDetailActivity::preventAutoSleep() { return agentscreens::requestWaiting(); }

void AgentDetailActivity::onEnter() {
  Activity::onEnter();
  if (const Link* link = agentlinksvc::link()) {
    if (const Attention* a = link->model().attentionForSession(sid)) rid = a->rid;
  }
  if (requestOnly && rid == 0) {
    finish();  // answered meanwhile: back to the keyboard
    return;
  }
  {
    RenderLock lock;
    rebuild();
    layout();
  }
  repaint();
}

void AgentDetailActivity::rebuild() {
  Link* link = agentlinksvc::link();
  if (!link) return;
  scannedVersion = link->version();
  const agentlink::Model& m = link->model();
  const Attention* a = rid ? m.attentionFor(rid) : m.attentionForSession(sid);
  if (a && rid == 0) rid = a->rid;
  const agentlink::Session* s = sessionOf(m, sid);
  repo = s && s->repo[0] ? s->repo : (a && a->title[0] ? a->title : tr(STR_AGENTS));
  claude = agentscreens::isClaude(s);

  // Fetch the whole text once when the request only carries a preview.
  if (a && !detailRequested && a->textLen > strlen(a->text) && a->textLen <= agentlink::DETAIL_MAX &&
      link->privacy() != AL_PRIVACY_META) {
    detailRequested = true;
    link->fetchDetail(a->rid);
  }

  buttonCount = 0;
  const auto add = [this](const Kind kind, const Shape shape, const char* label, const uint16_t hold,
                          const bool filled = false, const uint8_t ba = 0, const uint8_t bb = 0) {
    if (buttonCount >= static_cast<int>(MAX_BUTTONS)) return;
    Button& b = buttons[buttonCount++];
    b = Button{};
    b.kind = kind;
    b.shape = shape;
    b.a = ba;
    b.b = bb;
    b.holdMs = hold;
    b.filled = filled;
    snprintf(b.label, sizeof(b.label), "%s", label);
  };

  requestIndex = 0;
  requestCount = static_cast<int>(m.attentionCount());
  if (a) {
    for (size_t i = 0; i < m.attentionCount(); ++i) {
      if (m.attention(i).rid == a->rid) requestIndex = static_cast<int>(i + 1);
    }
    title = a->title[0] ? a->title : tr(STR_AGENTS);
    question = a->questionCount > 0;
    const agentlink::Detail& d = link->detail();
    if (question) {
      body.clear();
      for (uint8_t q = 0; q < a->questionCount; ++q) {
        if (!body.empty()) body += "\n";
        body += a->questions[q].text;
      }
      for (uint8_t q = 0; q < a->questionCount; ++q) {
        const agentlink::Question& qu = a->questions[q];
        for (uint8_t o = 0; o < qu.optCount; ++o) {
          char label[56];
          snprintf(label, sizeof(label), "%s %s", (picks[q] & (1u << o)) ? "\xE2\x97\x8F" : "\xE2\x97\x8B", qu.opts[o]);
          add(Kind::Toggle, Shape::Row, label, 0, false, q, o);
        }
      }
      bool complete = true;
      for (uint8_t q = 0; q < a->questionCount; ++q) complete &= picks[q] != 0;
      if (complete) add(Kind::Send, Shape::Big, tr(STR_AGENTS_SEND), agentlink::APPROVE_HOLD_MS, true);
    } else {
      // The link's detail is this request's text only without rv: with it, it is Review's body.
      const bool mine = d.rid == a->rid && d.rv == 0;
      body = mine && d.done && !d.failed ? d.text : a->text;
      if (mine && !d.done && !d.failed) body += " \xE2\x80\xA6";
      if (a->hasRule) {
        body += "\n\n";
        body += a->rule;
      }
      const bool options = a->offers(AL_ACTION_REPLY) && a->optCount > 0;
      if (options) {
        for (uint8_t i = 0; i < a->optCount; ++i) {
          const bool grant = (a->grantMask & (1u << i)) != 0;
          add(Kind::Option, Shape::Row, a->opts[i], grant ? agentlink::GRANT_HOLD_MS : 0, false, i);
        }
      } else if (a->offers(AL_ACTION_APPROVE)) {
        add(Kind::Approve, Shape::Big, tr(STR_AGENTS_APPROVE), agentlink::APPROVE_HOLD_MS, true);
      }
      if (!options && a->offers(AL_ACTION_DENY)) add(Kind::Deny, Shape::Big, tr(STR_AGENTS_DENY), 0);
      if (a->offers(AL_ACTION_APPROVE) && a->hasRule) {
        add(Kind::Always, Shape::Small, tr(STR_AGENTS_ALWAYS), agentlink::GRANT_HOLD_MS);
      }
    }
    if (a->offers(AL_ACTION_ACK)) add(Kind::Dismiss, Shape::Small, tr(STR_AGENTS_DISMISS), 0);
    if (a->offers(AL_ACTION_FOCUS)) add(Kind::Focus, Shape::Small, tr(STR_AGENTS_OPEN_ON_PC), 0);
  } else {
    rid = 0;
    title.clear();
    body.clear();
    const uint32_t now = link->unixNow();
    stateGlyph = s ? &agentscreens::stateGlyph(*s, false, true) : &agentglyph::idle44;
    agentscreens::formatAge(stateAge, sizeof(stateAge), now, s ? s->tst : 0);
    for (size_t i = 0; i < agentlink::MAX_STEPS; ++i) {
      steps[i] = s ? s->steps[i] : agentlink::Step::None;
      agentscreens::formatAge(stepAge[i], sizeof(stepAge[i]), now, s ? s->stepAt[i] : 0);
    }
    const uint32_t newLm = s ? s->lm : 0;
    if (newLm != lm || (s && preview != s->lp)) cardWidth = 0;  // re-wrap the card
    lm = newLm;
    preview = s ? s->lp : "";
    // Privacy meta: the daemon says a message exists (ll) but sends no text, and refuses the fetch.
    cardInert = lm != 0 && preview.empty();
    if (lm && !cardInert) add(Kind::Message, Shape::Card, "", 0);
    // Glyphs alone when the two share the row; Open on PC keeps its label when alone.
    const bool keys = agentscreens::canType(*link, sid);
    if (keys) add(Kind::Keys, Shape::Big, "", 0, true);
    add(Kind::Focus, Shape::Big, keys ? "" : tr(STR_AGENTS_OPEN_ON_PC), 0);
  }
  if (selected >= buttonCount) selected = buttonCount > 0 ? buttonCount - 1 : 0;
  layoutWidth = 0;  // re-wrap
}

// Places the buttons from the bottom up (rows, then the big pair, then the small ones) and the
// text box between the title and them; wraps the text.
void AgentDetailActivity::layout() {
  const Box area = agentscreens::screenArea(renderer);
  const int left = area.x + 16;
  const int width = area.w - 32;
  const int half = (width - BUTTON_GAP) / 2;

  // Group the buttons into lines: rows alone, big and small two to a line.
  struct Line {
    int first;
    int count;
    int h;
  };
  Line linesOut[MAX_BUTTONS];
  int nLines = 0;
  for (int i = 0; i < buttonCount;) {
    const Shape shape = buttons[i].shape;
    if (shape == Shape::Card) {  // placed below, under the steps
      ++i;
      continue;
    }
    int count = 1;
    if (shape != Shape::Row && i + 1 < buttonCount && buttons[i + 1].shape == shape) count = 2;
    const int h = shape == Shape::Big ? BIG_H : shape == Shape::Small ? SMALL_H : ROW_H;
    linesOut[nLines++] = Line{i, count, h};
    i += count;
  }
  int y = area.y + area.h - 20;
  for (int l = nLines - 1; l >= 0; --l) {
    y -= linesOut[l].h;
    for (int k = 0; k < linesOut[l].count; ++k) {
      Button& b = buttons[linesOut[l].first + k];
      const int w = linesOut[l].count == 2 ? half : width;
      b.box = Box{left + k * (half + BUTTON_GAP), y, w, linesOut[l].h};
    }
    y -= BUTTON_GAP;
  }
  const int buttonsTop = y + BUTTON_GAP;

  if (rid == 0) {
    // The message card: under the state row (glyph, steps and their ages), above the buttons.
    if (lm == 0) return;
    const int top = area.y + agentscreens::HEADER_H + 24 + SMALL_TILE + 6 + renderer.getLineHeight(UI_10_FONT_ID) + 16;
    const int h = std::min(CARD_H, buttonsTop - 20 - top);
    cardBox = Box{left, top, width, std::max(h, 80)};
    for (int i = 0; i < buttonCount; ++i) {
      if (buttons[i].shape == Shape::Card) buttons[i].box = cardBox;
    }
    const int wrapW = cardBox.w - 2 * CARD_PAD;
    if (wrapW == cardWidth) return;
    cardWidth = wrapW;
    const int textTop = cardBox.y + CARD_PAD + 30 + 12;
    const int lineH = renderer.getLineHeight(agentscreens::BODY_FONT_ID);
    const int maxLines = std::max(1, (cardBox.y + cardBox.h - 14 - textTop) / lineH);
    // The preview is one paragraph; the last line that fits ends in an ellipsis.
    cardLines = agentscreens::wrapLines(renderer, agentscreens::BODY_FONT_ID, preview, wrapW, maxLines);
    return;
  }
  const int top = area.y + agentscreens::HEADER_H + 22 + 34 + 16;
  const int bottom = std::max(top + 80, buttonsTop - 16 - FEEDBACK_H);
  textBox = Box{area.x + MARGIN, top, area.w - 2 * MARGIN, bottom - top};
  const int lineH = renderer.getLineHeight(BODY_FONT);
  linesPerPage = std::max(1, (textBox.h - 28) / lineH);
  const int wrapW = textBox.w - 32;
  if (wrapW == layoutWidth) return;
  layoutWidth = wrapW;
  lines = agentscreens::wrapLines(renderer, BODY_FONT, body, wrapW, MAX_LINES);
  const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
  page = std::min(page, pages - 1);
}

void AgentDetailActivity::hashScreen() {
  // Urgent: the request (its title, text and answers) and the reply to a command.
  agentlink::Fnv urgent;
  urgent.add(rid);
  urgent.add(static_cast<uint32_t>(requestCount));
  urgent.add(feedback);
  urgent.add(feedbackMsg);
  for (int i = 0; i < buttonCount; ++i) {
    urgent.byte(static_cast<uint8_t>(buttons[i].kind));
    urgent.add(buttons[i].label);
  }
  // A message arriving or going moves the buttons and adds the card: what taps act on.
  urgent.add(lm);
  urgent.byte(cardInert ? 1 : 0);
  if (rid) {
    urgent.add(title.c_str());
    urgent.add(body.c_str());
  }
  agentlink::Fnv all;
  all.add(urgent.value());
  all.add(repo.c_str());
  all.add(stateAge);
  const uintptr_t glyphId = reinterpret_cast<uintptr_t>(stateGlyph);
  all.add(&glyphId, sizeof(glyphId));
  all.add(steps, sizeof(steps));
  for (const auto& age : stepAge) all.add(age);
  all.add(preview.c_str());
  all.add(static_cast<uint32_t>(selected));
  all.add(static_cast<uint32_t>(page));
  all.byte(hold.armed() ? 1 : 0);
  wantUrgent = urgent.value();
  wantAll = all.value();
}

// A command just went out: hold the repaint briefly so its result folds into it. Nothing sent
// (refused locally, or let go too early) repaints at once.
void AgentDetailActivity::repaintAfterActivate() {
  if (pendingCmd) {
    foldUntil = millis() + CMD_FOLD_MS;
    if (foldUntil == 0) foldUntil = 1;
    return;
  }
  repaint();
}

void AgentDetailActivity::repaint() {
  foldUntil = 0;
  hashScreen();
  gate.show(wantUrgent, wantAll, millis());
  requestUpdate();
}

void AgentDetailActivity::openMessage() {
  auto screen = makeUniqueNoThrow<AgentMessageActivity>(renderer, mappedInput, sid);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: message screen (%u bytes)", static_cast<unsigned>(sizeof(AgentMessageActivity)));
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { returned(); });
}

bool AgentDetailActivity::reviewable() const {
  const Link* link = agentlinksvc::link();
  if (!link || !rid || link->privacy() == AL_PRIVACY_META) return false;
  const Attention* a = link->model().attentionFor(rid);
  return a && a->questionCount == 0 && (a->rv != 0 || a->textLen > strlen(a->text));
}

void AgentDetailActivity::openReview() {
  const Link* link = agentlinksvc::link();
  const Attention* a = link && rid ? link->model().attentionFor(rid) : nullptr;
  if (!a) return;
  auto screen = makeUniqueNoThrow<AgentMessageActivity>(renderer, mappedInput, a->sid, a->rid);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: review screen (%u bytes)", static_cast<unsigned>(sizeof(AgentMessageActivity)));
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { returned(); });
}

void AgentDetailActivity::openKeys() {
  auto screen = makeUniqueNoThrow<AgentKeysActivity>(renderer, mappedInput, sid);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: keyboard screen (%u bytes)", static_cast<unsigned>(sizeof(AgentKeysActivity)));
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { returned(); });
}

void AgentDetailActivity::returned() {
  // The activity manager repaints this screen now; mark what it will show.
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  {
    RenderLock lock(*this);
    rebuild();
    layout();
  }
  hashScreen();
  gate.show(wantUrgent, wantAll, millis());
}

bool AgentDetailActivity::activate(const Button& button, const uint32_t heldMs) {
  Link* link = agentlinksvc::link();
  if (!link) return false;
  if (button.kind == Kind::Message) {
    openMessage();
    return true;
  }
  if (button.kind == Kind::Keys) {
    openKeys();
    return true;
  }
  if (button.holdMs && heldMs < button.holdMs) {
    // Let go too early: nothing is sent; say the answer needs a hold.
    feedback = tr(STR_AGENTS_HOLD);
    feedbackMsg[0] = '\0';
    return false;
  }
  uint32_t id = 0;
  switch (button.kind) {
    case Kind::Approve:
      id = link->approve(rid, heldMs);
      break;
    case Kind::Always:
      id = link->approveRule(rid, heldMs);
      break;
    case Kind::Deny:
      id = link->deny(rid);
      break;
    case Kind::Option:
      id = link->reply(rid, button.a, button.holdMs ? heldMs : 0);
      break;
    case Kind::Toggle: {
      const Attention* a = link->model().attentionFor(rid);
      if (!a || button.a >= a->questionCount) return false;
      const uint8_t bit = static_cast<uint8_t>(1u << button.b);
      picks[button.a] = a->questions[button.a].multi ? static_cast<uint8_t>(picks[button.a] ^ bit) : bit;
      RenderLock lock(*this);
      rebuild();
      layout();
      return false;
    }
    case Kind::Send: {
      const Attention* a = link->model().attentionFor(rid);
      if (!a) return false;
      id = link->answer(rid, picks, a->questionCount, heldMs);
      break;
    }
    case Kind::Dismiss:
      id = link->ack(sid);
      break;
    case Kind::Focus:
      id = link->focus(sid, rid);
      break;
    case Kind::Keys:
    case Kind::Message:
      break;  // opened above
  }
  pendingCmd = id;
  pendingAnswers = button.kind != Kind::Focus;
  LOG_INF("ALINK", "cmd %u sent: kind %d sid %u rid %u", static_cast<unsigned>(id), static_cast<int>(button.kind),
          static_cast<unsigned>(sid), static_cast<unsigned>(rid));
  feedback = id ? tr(STR_AGENTS_SENT) : tr(STR_AGENTS_REFUSED);
  feedbackMsg[0] = '\0';
  return false;
}

bool AgentDetailActivity::switchRequest(const int step) {
  const Link* link = agentlinksvc::link();
  if (!link) return false;
  const agentlink::Model& m = link->model();
  const int n = static_cast<int>(m.attentionCount());
  if (n == 0) return false;
  int at = -1;
  for (int i = 0; i < n; ++i) {
    if (m.attention(i).rid == rid) at = i;
  }
  const int next = at < 0 ? 0 : ((at + step) % n + n) % n;
  if (at >= 0 && next == at) return false;
  const Attention& a = m.attention(next);
  rid = a.rid;
  sid = a.sid;
  memset(picks, 0, sizeof(picks));
  page = 0;
  selected = 0;
  detailRequested = false;
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  {
    RenderLock lock(*this);
    rebuild();
    layout();
  }
  repaint();
  return true;
}

void AgentDetailActivity::loop() {
  Link* link = agentlinksvc::link();
  if (!link) {
    finish();  // USB gone
    return;
  }
  if (requestOnly && rid == 0) {
    finish();
    return;
  }
  // The request was answered here or on the PC, or it expired: the next one, or back.
  if (rid && !link->model().attentionFor(rid)) {
    pendingCmd = 0;
    if (!switchRequest(1)) finish();
    return;
  }
  const agentlink::CmdOutcome& out = link->lastOutcome();
  if (pendingCmd && out.id == pendingCmd) {
    pendingCmd = 0;
    LOG_INF("ALINK", "cmd %u %s: %s", static_cast<unsigned>(out.id), out.ok ? "ok" : "refused", out.msg);
    feedback = out.ok ? tr(STR_AGENTS_DONE) : tr(STR_AGENTS_REFUSED);
    if (out.ok) {
      feedbackMsg[0] = '\0';
    } else {
      snprintf(feedbackMsg, sizeof(feedbackMsg), "%s", out.msg);
    }
    scannedVersion = 0;  // rebuild below
    if (out.ok && pendingAnswers && rid) {
      // Accepted: the clear follows at once and closes the screen; paint only if it is late.
      foldUntil = millis() + ANSWER_CLEAR_MS;
      if (foldUntil == 0) foldUntil = 1;
    } else if (foldUntil) {
      {
        RenderLock lock(*this);
        rebuild();
        layout();
      }
      repaint();  // the held repaint, now showing how the command ended
    }
  }
  if (foldUntil && static_cast<long>(millis() - foldUntil) >= 0) {
    {
      RenderLock lock(*this);
      rebuild();
      layout();
    }
    repaint();  // no answer yet: show "Sent"
  }
  if (link->version() != scannedVersion) {
    {
      RenderLock lock(*this);
      rebuild();
      layout();
    }
    hashScreen();
  }
  // While a command's result or the request's clear is awaited, its repaint is held (foldUntil).
  if (!foldUntil && gate.due(wantUrgent, wantAll, millis())) repaint();

  if (!hold.active() && agentscreens::wentBack(mappedInput, backBox)) {
    finish();
    return;
  }

  if (handleTouch()) return;

  const Button* button = selected < buttonCount ? &buttons[selected] : nullptr;
  const AgentHold::Event key = hold.pollKey(mappedInput, button ? selected : -1, button ? button->holdMs : 0, millis());
  if (key == AgentHold::Event::Armed) {
    // A buzz says let go to send; without one the button inverts (one repaint).
    if (!AgentHold::armedCue()) repaint();
    return;
  }
  if (key == AgentHold::Event::Up) {
    if (button && activate(*button, hold.heldMs())) return;
    {
      RenderLock lock(*this);
      rebuild();
      layout();
    }
    repaintAfterActivate();
    return;
  }
  if (hold.active()) return;  // no navigation mid-hold

  // Side keys: the previous / next waiting request; with one, they page its text.
  const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down);
  const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up);
  if (next || prev) {
    if (rid && requestCount > 1) {
      switchRequest(next ? 1 : -1);
      return;
    }
    const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
    const int to = std::clamp(page + (next ? 1 : -1), 0, pages - 1);
    if (to != page) {
      page = to;
      repaint();
    }
    return;
  }
  // Front buttons (button boards): move between the answers.
  if (mappedInput.wasReleased(MappedInputManager::Button::Right) && buttonCount > 0) {
    selected = (selected + 1) % buttonCount;
    repaint();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Left) && buttonCount > 0) {
    selected = (selected + buttonCount - 1) % buttonCount;
    repaint();
  }
}

int AgentDetailActivity::buttonAt(const int x, const int y) const {
  for (int i = 0; i < buttonCount; ++i) {
    if (buttons[i].box.contains(x, y)) return i;
  }
  return -1;
}

// Returns true while a touch owns the screen (a finger is down on a button, or it just acted).
bool AgentDetailActivity::handleTouch() {
  if (!mappedInput.hasTouch() || hold.byConfirm()) return false;
  if (!hold.active()) {
    // A swipe up/down in the text box pages it.
    int sx = 0, sy = 0;
    const auto swipe = mappedInput.wasSwipe(&sx, &sy);
    if (rid && (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) &&
        textBox.contains(sx, sy)) {
      const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
      const int to = std::clamp(page + (swipe == MappedInputManager::SwipeDir::Up ? 1 : -1), 0, pages - 1);
      if (to != page) {
        page = to;
        repaint();
      }
      return true;
    }
    // A tap in the text box opens Review when there is more to read than the box shows.
    int tx = 0, ty = 0;
    if (rid && mappedInput.wasScreenTapped(tx, ty) && textBox.contains(tx, ty) && reviewable()) {
      openReview();
      return true;
    }
  }
  const AgentHold::Event ev = hold.pollTouch(
      mappedInput, [this](const int x, const int y) { return buttonAt(x, y); },
      [this](const int i) { return static_cast<uint32_t>(buttons[i].holdMs); }, millis());
  switch (ev) {
    case AgentHold::Event::None:
      return hold.active();
    case AgentHold::Event::Down:
      selected = hold.target();  // no repaint yet: a tap repaints once, when it acts
      return true;
    case AgentHold::Event::Armed:
      // Held long enough: a buzz says let go to send, saving the panel a refresh; without one the
      // button inverts instead (one repaint).
      if (!AgentHold::armedCue()) repaint();
      return true;
    case AgentHold::Event::Up: {
      // A finger that slid off the button (or swiped) sends nothing.
      const Button* button = selected < buttonCount ? &buttons[selected] : nullptr;
      if (button && hold.onTarget() && activate(*button, hold.heldMs())) return true;
      {
        RenderLock lock(*this);
        rebuild();
        layout();
      }
      repaintAfterActivate();
      return true;
    }
  }
  return true;
}

void AgentDetailActivity::render(RenderLock&&) {
  layout();  // orientation may have changed
  const Box area = agentscreens::screenArea(renderer);
  renderer.clearScreen();
  backBox = agentscreens::drawHeader(renderer, repo.c_str(), claude ? &agentglyph::spark28 : nullptr);

  if (rid) {
    // What is asked: the kind glyph and the title, "1 / 2" when more wait.
    const int ky = area.y + agentscreens::HEADER_H + 22;
    agentscreens::drawGlyph(renderer, question ? agentglyph::question34 : agentglyph::run34, area.x + MARGIN, ky);
    int titleRight = area.x + area.w - MARGIN;
    if (requestCount > 1 && requestIndex > 0) {
      char chip[12];
      snprintf(chip, sizeof(chip), "%d / %d", requestIndex, requestCount);
      const int cw = renderer.getTextWidth(UI_10_FONT_ID, chip) + 20;
      const int ch = renderer.getLineHeight(UI_10_FONT_ID) + 10;
      const int cx = titleRight - cw;
      renderer.drawRoundedRect(cx, ky + (34 - ch) / 2, cw, ch, 2, ch / 2, true);
      renderer.drawText(UI_10_FONT_ID, cx + 10, ky + (34 - ch) / 2 + 5, chip);
      titleRight = cx - 10;
    }
    const int tx = area.x + MARGIN + 34 + 12;
    const int th = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
    const std::string t =
        renderer.truncatedText(NOTOSANS_18_FONT_ID, title.c_str(), titleRight - tx, EpdFontFamily::BOLD);
    renderer.drawText(NOTOSANS_18_FONT_ID, tx, ky + (34 - th) / 2, t.c_str(), true, EpdFontFamily::BOLD);

    // The text, paged in its box.
    renderer.drawRoundedRect(textBox.x, textBox.y, textBox.w, textBox.h, 2, 8, true);
    const int lineH = renderer.getLineHeight(BODY_FONT);
    int y = textBox.y + 14;
    const int first = page * linesPerPage;
    for (int i = first; i < first + linesPerPage && i < static_cast<int>(lines.size()); ++i) {
      renderer.drawText(BODY_FONT, textBox.x + 16, y, lines[i].c_str());
      y += lineH;
    }
    const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
    if (pages > 1) {
      char pageText[16];
      snprintf(pageText, sizeof(pageText), "%d/%d", page + 1, pages);
      const int w = renderer.getTextWidth(SMALL_FONT_ID, pageText);
      renderer.drawText(SMALL_FONT_ID, textBox.x + textBox.w - w - 10,
                        textBox.y + textBox.h - renderer.getLineHeight(SMALL_FONT_ID) - 6, pageText);
    }
  } else if (lm) {
    // Frame 9: the state and its age, the steps as one row of small tiles on the right, then the
    // message card.
    const int sy = area.y + agentscreens::HEADER_H + 24;
    const int gy = sy + (SMALL_TILE - 44) / 2;
    if (stateGlyph) agentscreens::drawGlyph(renderer, *stateGlyph, area.x + MARGIN, gy);
    const int ah = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
    renderer.drawText(NOTOSANS_18_FONT_ID, area.x + MARGIN + 44 + 14, gy + (44 - ah) / 2, stateAge, true,
                      EpdFontFamily::BOLD);
    constexpr int tileGap = 14;
    const int right = area.x + area.w - MARGIN;
    for (size_t i = 0; i < agentlink::MAX_STEPS; ++i) {
      if (steps[i] == agentlink::Step::None) break;
      const int x = right - static_cast<int>(agentlink::MAX_STEPS - i) * SMALL_TILE -
                    static_cast<int>(agentlink::MAX_STEPS - 1 - i) * tileGap;
      const bool newest = i == 0;
      if (newest) {
        renderer.fillRoundedRect(x, sy, SMALL_TILE, SMALL_TILE, 10, Color::Black);
      } else {
        renderer.drawRoundedRect(x, sy, SMALL_TILE, SMALL_TILE, 2, 10, true);
      }
      agentscreens::drawGlyph(renderer, agentscreens::stepGlyph(steps[i], true), x + (SMALL_TILE - 36) / 2,
                              sy + (SMALL_TILE - 36) / 2, !newest);
      const int w = renderer.getTextWidth(UI_10_FONT_ID, stepAge[i]);
      renderer.drawText(UI_10_FONT_ID, x + (SMALL_TILE - w) / 2, sy + SMALL_TILE + 6, stepAge[i]);
    }
    // The card: the bubble and a chevron, then the start of the message (no page count: the
    // reader's pages are known only once the text is fetched). Under privacy meta only the bubble:
    // there is no text to show or fetch.
    const Box& c = cardBox;
    renderer.drawRoundedRect(c.x, c.y, c.w, c.h, 3, 12, true);
    agentscreens::drawGlyph(renderer, agentglyph::bubble30, c.x + CARD_PAD, c.y + CARD_PAD);
    if (!cardInert) {
      agentscreens::drawGlyph(renderer, agentglyph::next24, c.x + c.w - CARD_PAD - 24, c.y + CARD_PAD + 3);
      const int lineH = renderer.getLineHeight(agentscreens::BODY_FONT_ID);
      int y = c.y + CARD_PAD + 30 + 12;
      for (const auto& line : cardLines) {
        renderer.drawText(agentscreens::BODY_FONT_ID, c.x + CARD_PAD, y, line.c_str());
        y += lineH;
      }
    }
    if (!mappedInput.hasTouch() && selected < buttonCount && buttons[selected].shape == Shape::Card) {
      renderer.drawRoundedRect(c.x + 6, c.y + 6, c.w - 12, c.h - 12, 2, 8, true);
    }
  } else {
    // The state and how long since it changed.
    const int sy = area.y + agentscreens::HEADER_H + 28;
    if (stateGlyph) agentscreens::drawGlyph(renderer, *stateGlyph, area.x + MARGIN, sy);
    const int ah = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
    renderer.drawText(NOTOSANS_18_FONT_ID, area.x + MARGIN + 44 + 14, sy + (44 - ah) / 2, stateAge, true,
                      EpdFontFamily::BOLD);
    // The last three steps, newest first and black.
    const int dy = sy + 44 + 24;
    renderer.fillRect(area.x + MARGIN, dy, area.w - 2 * MARGIN, 2, true);
    const int ty = dy + 22;
    const int span = area.w - 2 * MARGIN - STEP_TILE;
    const int ageH = renderer.getLineHeight(UI_10_FONT_ID);
    for (size_t i = 0; i < agentlink::MAX_STEPS; ++i) {
      if (steps[i] == agentlink::Step::None) break;
      const int x = area.x + MARGIN + span * static_cast<int>(i) / static_cast<int>(agentlink::MAX_STEPS - 1);
      const bool newest = i == 0;
      if (newest) {
        renderer.fillRoundedRect(x, ty, STEP_TILE, STEP_TILE, 12, Color::Black);
      } else {
        renderer.drawRoundedRect(x, ty, STEP_TILE, STEP_TILE, 2, 12, true);
      }
      agentscreens::drawGlyph(renderer, agentscreens::stepGlyph(steps[i]), x + (STEP_TILE - 48) / 2,
                              ty + (STEP_TILE - 48) / 2, !newest);
      const int w = renderer.getTextWidth(UI_10_FONT_ID, stepAge[i]);
      renderer.drawText(UI_10_FONT_ID, x + (STEP_TILE - w) / 2, ty + STEP_TILE + 8, stepAge[i]);
    }
    (void)ageH;
  }

  // How the last answer went, just above the buttons.
  if (feedback && buttonCount > 0) {
    char text[80];
    snprintf(text, sizeof(text), "%s%s%s", feedback, feedbackMsg[0] ? ": " : "", feedbackMsg);
    const Button& first = buttons[0].shape == Shape::Card && buttonCount > 1 ? buttons[1] : buttons[0];
    const int fy = first.box.y - 12 - renderer.getLineHeight(UI_10_FONT_ID);
    renderer.drawCenteredText(UI_10_FONT_ID, fy, text);
  }

  const bool showSelection = !mappedInput.hasTouch();
  for (int i = 0; i < buttonCount; ++i) {
    const Button& b = buttons[i];
    if (b.shape == Shape::Card) continue;  // drawn above
    const Box& r = b.box;
    const bool inverted = hold.armed() && i == selected;
    const bool black = b.filled != inverted;
    const int border = b.shape == Shape::Big ? 3 : 2;
    if (black) {
      renderer.fillRoundedRect(r.x, r.y, r.w, r.h, 12, Color::Black);
    } else {
      renderer.drawRoundedRect(r.x, r.y, r.w, r.h, border, 12, true);
    }
    if (showSelection && i == selected) renderer.drawRoundedRect(r.x + 6, r.y + 6, r.w - 12, r.h - 12, 2, 8, !black);
    const agentglyph::Glyph* g = nullptr;
    switch (b.kind) {
      case Kind::Approve:
      case Kind::Send:
        g = &agentglyph::check36;
        break;
      case Kind::Deny:
        g = &agentglyph::cross36;
        break;
      case Kind::Always:
        g = &agentglyph::always28;
        break;
      case Kind::Focus:
        g = b.shape == Shape::Big ? &agentglyph::monitor34 : &agentglyph::monitor28;
        break;
      case Kind::Keys:
        g = &agentglyph::keyboard44;
        break;
      default:
        break;
    }
    const int lh = renderer.getLineHeight(UI_12_FONT_ID);
    if (g && b.label[0] == '\0') {
      // A glyph alone.
      agentscreens::drawGlyph(renderer, *g, r.x + (r.w - g->size) / 2, r.y + (r.h - g->size) / 2, !black);
    } else if (b.shape == Shape::Big && g && rid) {
      // Glyph over a small label.
      const int lw = renderer.getTextWidth(UI_12_FONT_ID, b.label, EpdFontFamily::BOLD);
      const int top = r.y + (r.h - (g->size + 6 + lh)) / 2;
      agentscreens::drawGlyph(renderer, *g, r.x + (r.w - g->size) / 2, top, !black);
      renderer.drawText(UI_12_FONT_ID, r.x + (r.w - lw) / 2, top + g->size + 6, b.label, !black, EpdFontFamily::BOLD);
    } else if (g) {
      // Glyph beside the label.
      const int lw = renderer.getTextWidth(UI_12_FONT_ID, b.label, EpdFontFamily::BOLD);
      const int x = r.x + (r.w - (g->size + 12 + lw)) / 2;
      agentscreens::drawGlyph(renderer, *g, x, r.y + (r.h - g->size) / 2, !black);
      renderer.drawText(UI_12_FONT_ID, x + g->size + 12, r.y + (r.h - lh) / 2, b.label, !black, EpdFontFamily::BOLD);
    } else {
      const std::string label = renderer.truncatedText(UI_12_FONT_ID, b.label, r.w - 32);
      const int x =
          b.shape == Shape::Row ? r.x + 16 : r.x + (r.w - renderer.getTextWidth(UI_12_FONT_ID, label.c_str())) / 2;
      renderer.drawText(UI_12_FONT_ID, x, r.y + (r.h - lh) / 2, label.c_str(), !black);
    }
  }

  if (rid && requestCount > 1) agentscreens::drawSideTabs(renderer);
  renderer.displayBuffer(agentscreens::nextRefresh(paintsUntilHalf));
}
#endif
