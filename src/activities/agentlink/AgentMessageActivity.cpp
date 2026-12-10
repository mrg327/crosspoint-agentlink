#if defined(CROSSPOINT_AGENTLINK)
#include "AgentMessageActivity.h"

#include <AgentLink/Link.h>
#include <AgentUi/Kinds.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "AgentCanvas.h"
#include "AgentKeysActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentDay.h"
#include "agentlink/AgentLinkService.h"

using agentlink::Attention;
using agentlink::Link;
using agentui::ReviewActions;
using agentui::ReviewButton;
using agentui::ReviewHit;
using agentui::ReviewKind;
using agentui::ReviewState;

namespace {
constexpr uint8_t MAX_REFETCHES = 2;
// An answer waits this long for its result (or the request's clear) before the screen repaints, so
// an accepted one paints nothing and a refused one costs one repaint.
constexpr unsigned long ANSWER_FOLD_MS = 1500;

static_assert(agentui::REVIEW_TEXT_MAX == agentlink::DETAIL_MAX, "Review holds what a fetch brings");

const agentlink::Session* sessionOf(const agentlink::Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}

// Seconds left in a request's answer window as of now, 0 for none (or none left).
uint32_t secondsLeft(const Attention& a, const Link& link) {
  if (a.leftMs > 0) {
    const uint32_t elapsed = static_cast<uint32_t>(millis()) - a.arrivedMs;
    return a.leftMs > elapsed ? (a.leftMs - elapsed + 999) / 1000 : 0;
  }
  const uint32_t now = link.unixNow();
  if (a.expUnix > 0 && now > 0) return a.expUnix > now ? a.expUnix - now : 0;
  return 0;
}

// How a request's own text reads: a shell command in Code, anything else as prose.
ReviewKind textKind(const agentlink::Session* s, const Attention& a) {
  const uint8_t k = agentui::toolKind(s ? s->tool : nullptr, a.text);
  return k == agentui::KIND_SHELL || k == agentui::KIND_GIT || k == agentui::KIND_TEST ? ReviewKind::Command
                                                                                       : ReviewKind::Text;
}

ReviewKind reviewKind(const uint8_t rv) { return rv == AL_REVIEW_KIND_DIFF ? ReviewKind::Diff : ReviewKind::Plan; }
}  // namespace

AgentMessageActivity::AgentMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t sid)
    : Activity("AgentMessage", renderer, mappedInput), sid(sid), rid(0) {}

AgentMessageActivity::AgentMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t sid,
                                           const uint32_t rid)
    : Activity("AgentMessage", renderer, mappedInput), sid(sid), rid(rid) {}

void AgentMessageActivity::onEnter() {
  Activity::onEnter();
  enteredAt = millis();
  body = makeUniqueNoThrow<agentui::ReviewText>();
  if (!body) LOG_ERR("ALINK", "OOM: review text (%u bytes)", static_cast<unsigned>(sizeof(agentui::ReviewText)));
  const Link* link = agentlinksvc::link();
  {
    RenderLock lock(*this);
    view = agentui::ReviewView{};
    view.state = ReviewState::Loading;
    view.request = rid != 0;
    const agentlink::Session* s = link ? sessionOf(link->model(), sid) : nullptr;
    const Attention* a = link && rid ? link->model().attentionFor(rid) : nullptr;
    const char* name = s && s->repo[0] ? s->repo : (a && a->title[0] ? a->title : tr(STR_AGENTS));
    agentlink::copyText(view.name, sizeof(view.name), name, strlen(name));
    if (rid) {
      if (a) {
        view.kind = a->rv ? reviewKind(a->rv) : textKind(s, *a);
        view.tool = agentui::toolKind(s ? s->tool : nullptr, a->text);
        view.hasCounts = a->rv == AL_REVIEW_KIND_DIFF && (a->addN || a->delN);
        view.addN = a->addN;
        view.delN = a->delN;
        // Allow and deny only; options, questions and the other answers stay on the request screen.
        const bool options = a->offers(AL_ACTION_REPLY) && a->optCount > 0;
        if (a->offers(AL_ACTION_APPROVE) && !options && a->questionCount == 0) view.actions = ReviewActions::Answer;
      }
    } else {
      view.kind = ReviewKind::Message;
      view.actions = ReviewActions::Message;
    }
    refreshLive();
    relayout();
  }
  startFetch();
  // Painted from loop(): once the text is in, or after FETCH_WAIT_MS with the hourglass.
}

void AgentMessageActivity::onExit() {
  // The activity manager holds the render lock here.
  view.body = nullptr;
  body.reset();
  agentscreens::leaving(renderer);
  Activity::onExit();
}

void AgentMessageActivity::startFetch() {
  Link* link = agentlinksvc::link();
  if (!link) {
    fetch = Fetch::Failed;
    takeFallback();
    return;
  }
  if (rid == 0) {
    if (const agentlink::Session* s = sessionOf(link->model(), sid)) lm = s->lm;
    if (lm && link->fetchLastMessage(sid)) {
      asked = Asked::Message;
      return;
    }
    fetch = Fetch::Failed;
    takeFallback();
    return;
  }
  const Attention* a = link->model().attentionFor(rid);
  if (!a) {
    fetch = Fetch::Failed;
    takeFallback();
    return;
  }
  // The review body when there is one (a daemon below 0.30 sends none: fetchReview returns 0).
  if (asked == Asked::None && a->rv && link->fetchReview(rid)) {
    asked = Asked::Review;
    return;
  }
  // Else the full text when the request holds only its start: the request screen may have it in
  // already (no second fetch, and the first paint shows it).
  const agentlink::Detail& d = link->detail();
  if (a->textLen > strlen(a->text) && d.rid == rid && d.rv == 0 && d.done && !d.failed) {
    fetch = Fetch::Done;
    take(d.text, std::min<size_t>(d.len, agentlink::DETAIL_MAX), textKind(sessionOf(link->model(), sid), *a));
    return;
  }
  if (a->textLen > strlen(a->text) && a->textLen <= agentlink::DETAIL_MAX && link->privacy() != AL_PRIVACY_META &&
      link->fetchDetail(rid)) {
    asked = Asked::Detail;
    return;
  }
  fetch = Fetch::Done;
  take(a->text, strlen(a->text), textKind(sessionOf(link->model(), sid), *a));
}

bool AgentMessageActivity::ours() const {
  const Link* link = agentlinksvc::link();
  if (!link) return false;
  const agentlink::Detail& d = link->detail();
  switch (asked) {
    case Asked::Review:
      return d.isReview(rid);
    case Asked::Detail:
      return rid != 0 && d.rid == rid && d.rv == 0;
    case Asked::Message:
      return d.isLastMessage(sid, lm);
    default:
      return false;
  }
}

void AgentMessageActivity::pollFetch() {
  Link* link = agentlinksvc::link();
  if (!link || fetch != Fetch::Waiting) return;
  const agentlink::Detail& d = link->detail();
  const bool mine = ours();
  if (mine && d.done) {
    fetch = Fetch::Done;
    ReviewKind kind = ReviewKind::Message;
    if (asked == Asked::Review) {
      kind = reviewKind(d.rv);
    } else if (asked == Asked::Detail) {
      const Attention* a = link->model().attentionFor(rid);
      kind = a ? textKind(sessionOf(link->model(), sid), *a) : view.kind;
    }
    take(d.text, std::min<size_t>(d.len, agentlink::DETAIL_MAX), kind);
  } else if (mine && d.failed) {
    denied = d.err == AL_RESULT_ERR_DENIED;
    if (asked == Asked::Review) {
      // No review after all: the request's full text instead.
      LOG_INF("ALINK", "review rid %u: not fetched, full text instead", static_cast<unsigned>(rid));
      startFetch();
      return;
    }
    fetch = Fetch::Failed;
    takeFallback();
  } else if (!mine && link->state() == agentlink::LinkState::Linked) {
    // A re-handshake or another screen's fetch replaced ours: ask again, a couple of times.
    bool sent = false;
    if (refetches < MAX_REFETCHES) {
      ++refetches;
      if (asked == Asked::Message) {
        if (const agentlink::Session* s = sessionOf(link->model(), sid)) lm = s->lm;
        sent = lm && link->fetchLastMessage(sid);
      } else if (asked == Asked::Review) {
        sent = link->fetchReview(rid) != 0;
      } else if (asked == Asked::Detail) {
        sent = link->fetchDetail(rid) != 0;
      }
    }
    if (!sent) {
      fetch = Fetch::Failed;
      takeFallback();
    }
  } else {
    return;
  }
  if (fetch != Fetch::Waiting) {
    // Sizes only: the text is agent content.
    LOG_INF("ALINK", "review %s %u: %s, %u bytes, %u lines, %u pages", rid ? "rid" : "sid",
            static_cast<unsigned>(rid ? rid : sid), fetch == Fetch::Done ? "in" : "not fetched",
            static_cast<unsigned>(body ? body->len : 0), static_cast<unsigned>(body ? body->count : 0),
            static_cast<unsigned>(view.pages));
  }
}

void AgentMessageActivity::takeFallback() {
  const Link* link = agentlinksvc::link();
  if (rid) {
    const Attention* a = link ? link->model().attentionFor(rid) : nullptr;
    if (a) {
      take(a->text, strlen(a->text), textKind(sessionOf(link->model(), sid), *a));
      return;
    }
  } else if (!denied && link) {
    // What the session holds: the message's start.
    if (const agentlink::Session* s = sessionOf(link->model(), sid)) {
      // A failed turn with no message: its error text (session er, proto 0.31).
      const char* text = !s->lp[0] && s->failedTurn && s->er[0] ? s->er : s->lp;
      take(text, strlen(text), ReviewKind::Message);
      return;
    }
  }
  take("", 0, view.kind);
}

void AgentMessageActivity::take(const char* text, const size_t len, const ReviewKind kind) {
  RenderLock lock(*this);
  view.kind = kind;
  if (!body) {
    view.body = nullptr;
    view.state = ReviewState::Empty;
    relayout();
    return;
  }
  agentui::setReviewText(*body, kind, text, len);
  relayout();
  {
    GfxCanvas canvas(renderer);
    agentui::indexReview(canvas, layout.text.w, *body);
  }
  view.body = body.get();
  view.state = body->count > 0 ? ReviewState::Ready : ReviewState::Empty;
  relayout();  // the pages, now that the index is in
}

void AgentMessageActivity::relayout() {
  const agentscreens::Box a = agentscreens::screenArea(renderer);
  agentui::layoutReview(agentui::Box{a.x, a.y, a.w, a.h}, view, layout);
  const int count = view.body ? view.body->count : 0;
  view.pages = static_cast<uint16_t>(agentui::reviewPages(count, layout.perPage, layout.perLast));
  if (view.page >= view.pages) view.page = static_cast<uint16_t>(view.pages - 1);
}

void AgentMessageActivity::refreshLive() {
  const Link* link = agentlinksvc::link();
  view.lost = !link || agentscreens::linkLost();
  view.battery = static_cast<int8_t>((std::min<int>(powerManager.getBatteryPercentage(), 100) + 12) / 25);
  if (!link) return;
  if (rid) {
    const Attention* a = link->model().attentionFor(rid);
    if (!a) {
      view.cleared = true;  // for good: a request that left does not come back
      view.armed = ReviewButton::None;
    } else {
      view.leftS = secondsLeft(*a, *link);
    }
    return;
  }
  const bool keys = agentscreens::canType(*link, sid);
  if (keys != view.keys) {
    view.keys = keys;
    relayout();
  }
}

void AgentMessageActivity::show() {
  {
    RenderLock lock(*this);
    refreshLive();
  }
  foldUntil = 0;
  painted = true;
  gate.show(agentui::urgentHash(view), agentui::allHash(view), millis());
  // A page turned, or the buttons came, went or changed: they wait for this paint. Not for the
  // armed cue or a refusal, which leave the buttons where they are (and a held finger on them).
  agentlink::Fnv face;
  face.add(static_cast<uint32_t>(view.page) | static_cast<uint32_t>(view.pages) << 16);
  face.byte(static_cast<uint8_t>(view.state));
  face.byte(static_cast<uint8_t>(view.actions));
  face.byte(static_cast<uint8_t>((view.cleared ? 1 : 0) | (view.lost ? 2 : 0) | (view.keys ? 4 : 0)));
  if (face.value() != shownFace) {
    shownFace = face.value();
    guard.arm();
  }
  requestUpdate();
}

void AgentMessageActivity::turnTo(const int page) {
  const int to = std::clamp(page, 0, static_cast<int>(view.pages) - 1);
  if (to == view.page) return;
  {
    RenderLock lock(*this);
    view.page = static_cast<uint16_t>(to);
    view.holdHint = false;
    view.refused = ReviewButton::None;
    view.reason[0] = '\0';
  }
  show();
}

int AgentMessageActivity::buttonAt(const int x, const int y) const {
  if (!guard.live(millis())) return -1;  // the buttons as drawn are not on the panel yet
  if (!layout.hasActions || view.page + 1 < view.pages || view.state == ReviewState::Loading || view.cleared ||
      view.lost) {
    return -1;
  }
  for (int i = 0; i < 2; ++i) {
    if (layout.action[i].contains(x, y)) return i;
  }
  return -1;
}

void AgentMessageActivity::openKeys() {
  auto screen = makeUniqueNoThrow<AgentKeysActivity>(renderer, mappedInput, sid);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: keyboard screen (%u bytes)", static_cast<unsigned>(sizeof(AgentKeysActivity)));
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult& r) {
    // Sent: back to where this was opened from, as from the keyboard there. Otherwise this page
    // again (the activity manager repaints it).
    if (!r.isCancelled) {
      finish();
      return;
    }
    {
      RenderLock lock(*this);
      refreshLive();
    }
    gate.show(agentui::urgentHash(view), agentui::allHash(view), millis());
  });
}

void AgentMessageActivity::act(const ReviewHit hit, const uint32_t heldMs) {
  Link* link = agentlinksvc::link();
  if (!link) return;
  uint32_t id = 0;
  ReviewButton button = ReviewButton::None;
  switch (hit) {
    case ReviewHit::Allow:
      // A request that cleared mid-hold (on the PC, or its window) takes no answer.
      if (view.cleared) return;
      // Let go before the hold time: nothing is sent. The first time, the hold mark shows inverted
      // and the page dots say to hold (one repaint); a new press ends a refusal's showing.
      if (heldMs < agentlink::APPROVE_HOLD_MS) {
        if (!view.holdHint) {
          {
            RenderLock lock(*this);
            view.holdHint = true;
            view.holdText = tr(STR_AGENTS_HOLD_HINT);
            view.refused = ReviewButton::None;
            view.reason[0] = '\0';
          }
          show();
        }
        return;
      }
      {
        RenderLock lock(*this);
        view.holdHint = false;
      }
      button = ReviewButton::Allow;
      id = link->approve(rid, heldMs);
      break;
    case ReviewHit::Deny:
      if (view.cleared) return;
      {
        RenderLock lock(*this);
        view.holdHint = false;
      }
      button = ReviewButton::Deny;
      id = link->deny(rid);
      break;
    case ReviewHit::Keys:
      openKeys();
      return;
    case ReviewHit::OnPc:
      // The PC shows the session; this screen stays as it is.
      id = link->focus(sid, rid);
      LOG_INF("ALINK", "cmd %u sent: focus sid %u", static_cast<unsigned>(id), static_cast<unsigned>(sid));
      return;
    default:
      return;
  }
  LOG_INF("ALINK", "cmd %u sent: %s rid %u", static_cast<unsigned>(id),
          button == ReviewButton::Allow ? "allow" : "deny", static_cast<unsigned>(rid));
  if (!id) {
    // Not sent (the link refused it locally): a cross on the button, at once.
    {
      RenderLock lock(*this);
      view.refused = button;
      view.reason[0] = '\0';
    }
    show();
    return;
  }
  pendingCmd = id;
  sent = button;
  foldUntil = millis() + ANSWER_FOLD_MS;
  agentday::petThank();  // an answer sent from the reader: Blot is happy on his next paint (FUN.md)
}

void AgentMessageActivity::loop() {
  Link* link = agentlinksvc::link();
  if (!link) {
    finish();  // USB gone
    return;
  }
  const unsigned long now = millis();

  // A command's result: an accepted answer closes the screen (the request's clear follows); a
  // refused one shows a cross on its button and the daemon's reason, in one repaint.
  const agentlink::CmdOutcome& out = link->lastOutcome();
  if (pendingCmd && out.id == pendingCmd) {
    pendingCmd = 0;
    LOG_INF("ALINK", "cmd %u %s: %s", static_cast<unsigned>(out.id), out.ok ? "ok" : "refused", out.msg);
    if (sent != ReviewButton::None) {
      if (out.ok) {
        // Accepted: the request's clear follows and closes this screen, so Focus under it never
        // paints the answered request (audit P1-5). A clear that is late closes it all the same.
        answered = true;
        if (!rid || !link->model().attentionFor(rid)) {
          finish();
          return;
        }
        foldUntil = now + ANSWER_FOLD_MS;
        return;
      }
      RenderLock lock(*this);
      view.refused = sent;
      agentlink::copyText(view.reason, sizeof(view.reason), out.msg, strlen(out.msg));
    }
    sent = ReviewButton::None;
    if (painted) show();
  }
  if (answered && foldUntil && static_cast<long>(now - foldUntil) >= 0) {
    finish();  // accepted, and the clear is late: close all the same
    return;
  }
  if (foldUntil && static_cast<long>(now - foldUntil) >= 0) {
    // No result yet: repaint (the inverted button goes), but keep `sent`, so a late accept or the
    // request's clear still closes the screen rather than drawing the buttons off.
    foldUntil = 0;
    show();
  }

  // The request left the reader: answered here (close), or on the PC or by its window (drawn off).
  if (rid && !view.cleared && !link->model().attentionFor(rid)) {
    if (answered || sent != ReviewButton::None) {
      finish();
      return;
    }
    LOG_INF("ALINK", "review rid %u: request cleared", static_cast<unsigned>(rid));
    {
      RenderLock lock(*this);
      refreshLive();
    }
    if (painted) show();
  }

  // A request's time left counts down (audit P1-10, the user test): looked at every few seconds,
  // painted only when the step it is drawn at changes (urgentHash), never during a hold.
  if (rid && painted && !view.cleared && view.leftS && !hold.active() && !foldUntil &&
      now - countdownCheckedAt >= COUNTDOWN_CHECK_MS) {
    countdownCheckedAt = now;
    if (const Attention* a = link->model().attentionFor(rid)) {
      {
        RenderLock lock(*this);
        view.leftS = secondsLeft(*a, *link);
      }
      if (gate.due(agentui::urgentHash(view), agentui::allHash(view), now)) show();
    }
  }

  if (fetch == Fetch::Waiting) {
    pollFetch();
    // The text came after the hourglass was painted: one repaint.
    if (painted && fetch != Fetch::Waiting) show();
  }
  if (!painted && (fetch != Fetch::Waiting || now - enteredAt >= FETCH_WAIT_MS)) show();
  if (!painted) return;

  const agentui::Box& back = layout.rail.back;
  if (!hold.active() && agentscreens::wentBack(mappedInput, agentscreens::Box{back.x, back.y, back.w, back.h})) {
    finish();
    return;
  }

  // The buttons of the last page: Allow needs a hold, the others are taps.
  const bool answer = view.actions == ReviewActions::Answer;
  const auto hitOf = [answer](const int i) {
    if (answer) return i == 0 ? ReviewHit::Allow : ReviewHit::Deny;
    return i == 0 ? ReviewHit::Keys : ReviewHit::OnPc;
  };
  const auto holdOf = [answer](const int i) { return answer && i == 0 ? agentlink::APPROVE_HOLD_MS : 0u; };
  AgentHold::Event ev =
      hold.pollTouch(mappedInput, [this](const int x, const int y) { return buttonAt(x, y); }, holdOf, now);
  if (ev == AgentHold::Event::None && !hold.active() && answer &&
      buttonAt(layout.action[0].x, layout.action[0].y) == 0) {
    // Button boards: Confirm on the last page holds Allow.
    ev = hold.pollKey(mappedInput, 0, agentlink::APPROVE_HOLD_MS, now);
  } else if (hold.byConfirm()) {
    ev = hold.pollKey(mappedInput, 0, agentlink::APPROVE_HOLD_MS, now);
  }
  if (ev == AgentHold::Event::Armed) {
    if (!AgentHold::armedCue()) {
      {
        RenderLock lock(*this);
        view.armed = ReviewButton::Allow;
      }
      show();
    }
    return;
  }
  if (ev == AgentHold::Event::Up) {
    const bool wasInverted = view.armed != ReviewButton::None;
    {
      RenderLock lock(*this);
      view.armed = ReviewButton::None;
    }
    if (hold.onTarget()) {
      act(hitOf(hold.target()), hold.heldMs());
      if (foldUntil) return;  // the repaint waits for the result
    }
    if (wasInverted) show();
    return;
  }
  if (hold.active() || ev == AgentHold::Event::Down) return;  // nothing navigates during a hold

  // Paging: the side keys, a sideways swipe, a tap on the right two thirds or the left third.
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    turnTo(view.page + 1);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
      mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    turnTo(view.page - 1);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    // Button boards: next page; on a message's last page, the keyboard.
    if (view.page + 1 < view.pages) {
      turnTo(view.page + 1);
    } else if (view.actions == ReviewActions::Message && view.keys && !view.lost) {
      openKeys();
    }
    return;
  }
  if (!mappedInput.hasTouch()) return;
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Left) {
    turnTo(view.page + 1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Right) {
    turnTo(view.page - 1);
    return;
  }
  int x = 0, y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;
  switch (agentui::hitReview(layout, view, x, y)) {
    case ReviewHit::Next:
      turnTo(view.page + 1);
      break;
    case ReviewHit::Prev:
      turnTo(view.page - 1);
      break;
    case ReviewHit::Kind:
      turnTo(view.pages - 1);  // the rail's kind glyph: straight to the end
      break;
    default:
      break;  // back and the buttons are handled above
  }
}

void AgentMessageActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  const uint32_t seq = guard.drawing();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  agentui::drawReview(canvas, layout, view);
  agentscreens::present(renderer, "review", started, !presented);
  presented = true;
  guard.shown(seq, millis());
}
#endif
