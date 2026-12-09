#if defined(CROSSPOINT_AGENTLINK)
#include "AgentDetailActivity.h"

#include <AgentLink/Link.h>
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
#include "AgentMessageActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"

using agentlink::Attention;
using agentlink::Link;
using agentui::FocusAct;
using agentui::FocusHit;
using agentui::FocusLeaf;

namespace {
const agentlink::Session* sessionOf(const agentlink::Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}

agentscreens::Box fromUi(const agentui::Box& b) { return agentscreens::Box{b.x, b.y, b.w, b.h}; }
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
  // It opens on the Request leaf when the agent has a waiting request, otherwise on Now.
  leaf = rid ? FocusLeaf::Request : FocusLeaf::Now;
  refresh();
  // A review body on its way: the first paint waits for it a moment (one refresh instead of two).
  if (view.hasRequest && view.loading) {
    openWaitUntil = millis() + OPEN_WAIT_MS;
    if (openWaitUntil == 0) openWaitUntil = 1;
    return;
  }
  repaint();
}

void AgentDetailActivity::rebuild() {
  Link* link = agentlinksvc::link();
  if (!link) return;
  scannedVersion = link->version();
  const agentlink::Model& m = link->model();
  const Attention* a = rid ? m.attentionFor(rid) : m.attentionForSession(sid);
  if (a && rid == 0) {
    rid = a->rid;
    leaf = FocusLeaf::Request;  // a request came: its leaf opens
  }
  if (requestOnly) leaf = FocusLeaf::Request;
  const agentlink::Session* s = sessionOf(m, sid);
  const agentlink::Detail& d = link->detail();
  const bool meta = link->privacy() == AL_PRIVACY_META;

  // The review body once, when the Request leaf shows a request that has one (and the link does not
  // hold it already, from Review).
  if (a && a->rv && leaf == FocusLeaf::Request && !reviewRequested && !meta && !d.isReview(a->rid)) {
    reviewRequested = true;
    if (link->fetchReview(a->rid) == 0) reviewGone = true;  // an older daemon: the text instead
  }
  if (a && d.isReview(a->rid) && d.failed) reviewGone = true;
  // Fetch the whole text once when the request only carries a preview (with a review body, only
  // once the body proved unavailable: the two share the link's one detail buffer).
  if (a && (a->rv == 0 || reviewGone) && !detailRequested && a->textLen > strlen(a->text) &&
      a->textLen <= agentlink::DETAIL_MAX && !meta && !(d.rid == a->rid && d.rv == 0)) {
    detailRequested = true;
    link->fetchDetail(a->rid);
  }

  buttonCount = 0;
  const auto add = [this](const Kind kind, const char* label, const uint16_t hold, const uint8_t ba = 0,
                          const uint8_t bb = 0) {
    if (buttonCount >= static_cast<int>(MAX_BUTTONS)) return;
    Button& b = buttons[buttonCount++];
    b = Button{};
    b.kind = kind;
    b.a = ba;
    b.b = bb;
    b.holdMs = hold;
    snprintf(b.label, sizeof(b.label), "%s", label);
  };

  if (a && leaf == FocusLeaf::Request) {
    if (a->questionCount > 0) {
      for (uint8_t q = 0; q < a->questionCount; ++q) {
        const agentlink::Question& qu = a->questions[q];
        for (uint8_t o = 0; o < qu.optCount; ++o) add(Kind::Toggle, qu.opts[o], 0, q, o);
      }
      bool complete = true;
      for (uint8_t q = 0; q < a->questionCount; ++q) complete &= picks[q] != 0;
      if (complete) add(Kind::Send, tr(STR_AGENTS_SEND), agentlink::APPROVE_HOLD_MS);
    } else {
      const bool options = a->offers(AL_ACTION_REPLY) && a->optCount > 0;
      if (options) {
        for (uint8_t i = 0; i < a->optCount; ++i) {
          const bool grant = (a->grantMask & (1u << i)) != 0;
          add(Kind::Option, a->opts[i], grant ? agentlink::GRANT_HOLD_MS : 0, i);
        }
      } else if (a->offers(AL_ACTION_APPROVE)) {
        add(Kind::Approve, tr(STR_AGENTS_APPROVE), agentlink::APPROVE_HOLD_MS);
      }
      if (!options && a->offers(AL_ACTION_DENY)) add(Kind::Deny, tr(STR_AGENTS_DENY), 0);
      if (a->offers(AL_ACTION_APPROVE) && a->hasRule) {
        add(Kind::Always, tr(STR_AGENTS_ALWAYS), agentlink::GRANT_HOLD_MS);
      }
    }
    if (a->offers(AL_ACTION_ACK)) add(Kind::Dismiss, tr(STR_AGENTS_DISMISS), 0);
    if (a->offers(AL_ACTION_FOCUS)) add(Kind::Focus, tr(STR_AGENTS_OPEN_ON_PC), 0);
    // Review sends nothing: it opens the request's body or whole text.
    if (reviewable()) add(Kind::Review, tr(STR_AGENTS_REVIEW), 0);
  } else {
    if (!a) rid = 0;
    const uint32_t newLm = s ? s->lm : 0;
    lm = newLm;
    // Privacy meta: the daemon says a message exists (ll) but sends no text, and refuses the fetch.
    cardInert = lm != 0 && (!s || s->lp[0] == '\0');
    if (lm && !cardInert) add(Kind::Message, "", 0);
    if (agentscreens::canType(*link, sid)) add(Kind::Keys, "", 0);
    add(Kind::Focus, tr(STR_AGENTS_OPEN_ON_PC), 0);
  }
  if (selected >= buttonCount) selected = buttonCount > 0 ? buttonCount - 1 : 0;

  // The view: the shell, the leaves and the board as acts, at the same indexes.
  agentui::FocusView& v = view;
  v.tabs = !requestOnly;
  v.lost = link->state() != agentlink::LinkState::Linked;
  v.battery = static_cast<int8_t>((std::min<int>(powerManager.getBatteryPercentage(), 100) + 12) / 25);
  v.waitCount = static_cast<uint8_t>(std::min<size_t>(m.attentionCount(), 255));
  v.waitIndex = 0;
  if (a) {
    for (size_t i = 0; i < m.attentionCount(); ++i) {
      if (m.attention(i).rid == a->rid) v.waitIndex = static_cast<uint8_t>(i + 1);
    }
  }
  if (s) {
    agentui::focusNowFrom(*s, a != nullptr, a && a->questionCount > 0, link->unixNow(), link->privacy(), v);
  } else {
    // A request whose session the reader does not hold: its title names the screen.
    const char* name = a && a->title[0] ? a->title : tr(STR_AGENTS);
    agentlink::copyText(v.name, sizeof(v.name), name, strlen(name));
    v.look = a ? agentui::Look::NeedsYou : agentui::Look::Idle;
    v.age[0] = '\0';
    v.summary[0] = '\0';
    v.preview[0] = '\0';
    v.stepCount = 0;
    v.lm = 0;
    v.cardInert = false;
  }
  if (!v.name[0] && a) agentlink::copyText(v.name, sizeof(v.name), a->title, strlen(a->title));
  if (a) {
    agentui::focusRequestFrom(*a, s, &d, link->privacy(), millis(), link->unixNow(), v, reviewGone);
  } else {
    v.hasRequest = false;
    v.rid = 0;
    v.leftS = 0;
  }
  v.leaf = a ? leaf : FocusLeaf::Now;
  v.actCount = static_cast<uint8_t>(buttonCount);
  for (int i = 0; i < buttonCount; ++i) {
    const Button& b = buttons[i];
    agentui::FocusActView& out = v.acts[i];
    out = agentui::FocusActView{};
    out.a = b.a;
    out.b = b.b;
    switch (b.kind) {
      case Kind::Approve:
        out.act = FocusAct::Allow;
        break;
      case Kind::Always:
        out.act = FocusAct::Always;
        break;
      case Kind::Deny:
        out.act = FocusAct::Deny;
        break;
      case Kind::Option:
        out.act = FocusAct::Option;
        break;
      case Kind::Toggle:
        out.act = FocusAct::Toggle;
        out.picked = b.a < agentlink::MAX_QUESTIONS && (picks[b.a] & (1u << b.b)) != 0;
        break;
      case Kind::Send:
        out.act = FocusAct::Send;
        break;
      case Kind::Dismiss:
        out.act = FocusAct::Dismiss;
        break;
      case Kind::Focus:
        out.act = FocusAct::OnPc;
        break;
      case Kind::Keys:
        out.act = FocusAct::Keys;
        break;
      case Kind::Message:
        out.act = FocusAct::Message;
        break;
      case Kind::Review:
        out.act = FocusAct::Review;
        break;
    }
    if (b.kind == Kind::Option || b.kind == Kind::Toggle) {
      agentlink::copyText(out.label, sizeof(out.label), b.label, strlen(b.label));
    }
  }
  v.selected = mappedInput.hasTouch() ? -1 : static_cast<int8_t>(selected);
  v.armed = hold.armed() && selected < buttonCount ? static_cast<int8_t>(selected) : -1;
  const bool refused = feedback == tr(STR_AGENTS_REFUSED) && feedbackAct >= 0 && feedbackAct < buttonCount;
  v.refused = refused ? static_cast<int8_t>(feedbackAct) : -1;
  agentlink::copyText(v.reason, sizeof(v.reason), refused ? feedbackMsg : "", refused ? strlen(feedbackMsg) : 0);
}

// Lays out the view and indexes its content box with the panel's metrics.
void AgentDetailActivity::layout() {
  const agentscreens::Box a = agentscreens::screenArea(renderer);
  agentui::layoutFocus(agentui::Box{a.x, a.y, a.w, a.h}, view, geo);
  if (!geo.text.empty()) {
    GfxCanvas canvas(renderer);
    agentui::indexFocusExcerpt(canvas, geo.text.w, view.excerpt);
  }
}

void AgentDetailActivity::refresh() {
  RenderLock lock(*this);
  rebuild();
  layout();
}

void AgentDetailActivity::hashScreen() {
  wantUrgent = agentui::urgentHash(view);
  wantAll = agentui::allHash(view);
}

// A command just went out: hold the repaint briefly so its result folds into it. Nothing sent, and
// nothing changed (a tap let go too early), paints nothing.
void AgentDetailActivity::repaintAfterActivate() {
  if (pendingCmd) {
    foldUntil = millis() + CMD_FOLD_MS;
    if (foldUntil == 0) foldUntil = 1;
    return;
  }
  hashScreen();
  if (wantAll == shownAll) return;
  repaint();
}

void AgentDetailActivity::repaint() {
  foldUntil = 0;
  openWaitUntil = 0;  // whatever painted first, the open wait is over
  hashScreen();
  shownAll = wantAll;
  gate.show(wantUrgent, wantAll, millis());
  LOG_INF("ALINK", "focus repaint: leaf %s rid %u acts %u", view.leaf == FocusLeaf::Request ? "request" : "now",
          static_cast<unsigned>(view.rid), static_cast<unsigned>(view.actCount));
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
  if (!a || a->questionCount > 0) return;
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
  // The activity manager repaints this screen now; mark what it will show. The screen opened may
  // have fetched into the link's one detail buffer: fetch ours again when it is gone.
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  reviewRequested = false;
  detailRequested = false;
  refresh();
  hashScreen();
  shownAll = wantAll;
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
  if (button.kind == Kind::Review) {
    openReview();
    return true;
  }
  if (button.holdMs && heldMs < button.holdMs) {
    // Let go too early: nothing is sent.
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
    case Kind::Review:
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
  selected = 0;
  pendingAnswers = false;
  detailRequested = false;
  reviewRequested = false;
  reviewGone = false;
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  leaf = FocusLeaf::Request;
  {
    RenderLock lock(*this);
    view.qIndex = 0;
    rebuild();
    layout();
  }
  repaint();
  return true;
}

bool AgentDetailActivity::switchAgent(const int step) {
  const Link* link = agentlinksvc::link();
  if (!link || requestOnly) return false;
  const agentlink::Model& m = link->model();
  uint8_t order[agentlink::MAX_SESSIONS];
  const int n = static_cast<int>(m.ordered(order, agentlink::MAX_SESSIONS));
  if (n < 2) return false;
  int at = -1;
  for (int i = 0; i < n; ++i) {
    if (m.session(order[i]).sid == sid) at = i;
  }
  const int next = at < 0 ? 0 : ((at + step) % n + n) % n;
  if (next == at) return false;
  sid = m.session(order[next]).sid;
  const Attention* a = m.attentionForSession(sid);
  rid = a ? a->rid : 0;
  leaf = rid ? FocusLeaf::Request : FocusLeaf::Now;
  memset(picks, 0, sizeof(picks));
  selected = 0;
  pendingAnswers = false;
  detailRequested = false;
  reviewRequested = false;
  reviewGone = false;
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  {
    RenderLock lock(*this);
    view.qIndex = 0;
    rebuild();
    layout();
  }
  repaint();
  return true;
}

void AgentDetailActivity::showLeaf(const FocusLeaf to) {
  if (to == leaf || (to == FocusLeaf::Request && rid == 0) || requestOnly) return;
  leaf = to;
  selected = 0;
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  refresh();
  repaint();
}

void AgentDetailActivity::turnLeaf(const int step) {
  // Two leaves today (Request and Now): either step turns to the other one.
  (void)step;
  if (rid == 0) return;
  showLeaf(leaf == FocusLeaf::Request ? FocusLeaf::Now : FocusLeaf::Request);
}

bool AgentDetailActivity::nextQuestion(const bool wrap) {
  if (view.qCount < 2) return false;
  const int next = view.qIndex + 1;
  if (next >= view.qCount && !wrap) return false;
  {
    RenderLock lock(*this);
    view.qIndex = static_cast<uint8_t>(next % view.qCount);
    // Confirm moves on with the screen: the new question's first pick.
    for (int i = 0; i < buttonCount; ++i) {
      if (buttons[i].kind == Kind::Toggle && buttons[i].a == view.qIndex) {
        selected = i;
        break;
      }
    }
    rebuild();
    layout();
  }
  repaint();
  return true;
}

bool AgentDetailActivity::advanceAfterPick(const Button& pressed) {
  if (pressed.kind != Kind::Toggle) return false;
  const Link* link = agentlinksvc::link();
  const Attention* a = link && rid ? link->model().attentionFor(rid) : nullptr;
  return a && pressed.a < a->questionCount && !a->questions[pressed.a].multi && nextQuestion(false);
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
  // The request was answered here or on the PC, or it expired: the next one, or back. On the Now
  // leaf the agent stays in view and its Request tab goes.
  if (rid && !link->model().attentionFor(rid)) {
    pendingCmd = 0;
    if (leaf == FocusLeaf::Request || pendingAnswers) {
      if (!switchRequest(1)) finish();
      return;
    }
    rid = 0;
    refresh();
    hashScreen();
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
      refresh();
      repaint();  // the held repaint, now showing how the command ended
    }
  }
  if (foldUntil && static_cast<long>(millis() - foldUntil) >= 0) {
    refresh();
    repaint();  // no answer yet: the armed button goes back
  }
  if (link->version() != scannedVersion) {
    refresh();
    hashScreen();
  }
  if (openWaitUntil) {
    // The first paint: once the review body is in, or after OPEN_WAIT_MS with the path and counts.
    if (view.loading && static_cast<long>(millis() - openWaitUntil) < 0) return;
    openWaitUntil = 0;
    repaint();
  }
  // While a command's result or the request's clear is awaited, its repaint is held (foldUntil).
  if (!foldUntil && gate.due(wantUrgent, wantAll, millis())) repaint();

  if (!hold.active() && agentscreens::wentBack(mappedInput, fromUi(geo.rail.back))) {
    finish();
    return;
  }

  if (handleTouch()) return;

  const Button* button = selected < buttonCount && !view.lost ? &buttons[selected] : nullptr;
  const AgentHold::Event key = hold.pollKey(mappedInput, button ? selected : -1, button ? button->holdMs : 0, millis());
  if (key == AgentHold::Event::Down) {
    feedback = nullptr;  // a refusal shows until the next press
    return;
  }
  if (key == AgentHold::Event::Armed) {
    // A buzz says let go to send; without one the button inverts (one repaint).
    if (!AgentHold::armedCue()) {
      refresh();
      repaint();
    }
    return;
  }
  if (key == AgentHold::Event::Up) {
    const int acted = selected;
    const Button pressed = button ? *button : Button{};
    if (button && activate(*button, hold.heldMs())) return;
    feedbackAct = acted;
    refresh();
    // A pick in a form moves on to the next question, as by touch.
    if (button && advanceAfterPick(pressed)) return;
    repaintAfterActivate();
    return;
  }
  if (hold.active()) return;  // no navigation mid-hold

  // Side keys: the previous / next leaf.
  const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down);
  const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up);
  if (next || prev) {
    // Without touch the "1/3" pill cannot be tapped: on the Request leaf with several waiting the side
    // keys move between the requests instead (as before Focus).
    if (!mappedInput.hasTouch() && leaf == FocusLeaf::Request && rid && view.waitCount > 1) {
      switchRequest(next ? 1 : -1);
      return;
    }
    turnLeaf(next ? 1 : -1);
    return;
  }
  // Front buttons (button boards): move between the answers shown.
  const bool right = mappedInput.wasReleased(MappedInputManager::Button::Right);
  const bool left = mappedInput.wasReleased(MappedInputManager::Button::Left);
  if ((right || left) && buttonCount > 0) {
    int to = selected;
    for (int k = 0; k < buttonCount; ++k) {
      to = (to + (right ? 1 : buttonCount - 1)) % buttonCount;
      // A form shows one question: another question's picks are reached by turning to it.
      if (!geo.acts[to].empty() || buttons[to].kind == Kind::Toggle) break;
    }
    selected = to;
    {
      RenderLock lock(*this);
      if (buttons[to].kind == Kind::Toggle) view.qIndex = buttons[to].a;
      rebuild();
      layout();
    }
    repaint();
  }
}

int AgentDetailActivity::buttonAt(const int x, const int y) const {
  if (view.lost) return -1;
  for (int i = 0; i < buttonCount; ++i) {
    if (geo.acts[i].contains(x, y)) return i;
  }
  return -1;
}

// Returns true while a touch owns the screen (a finger is down on a button, or it just acted).
bool AgentDetailActivity::handleTouch() {
  if (!mappedInput.hasTouch() || hold.byConfirm()) return false;
  if (!hold.active()) {
    // A sideways swipe turns the leaf; up or down, the agent.
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) {
      turnLeaf(swipe == MappedInputManager::SwipeDir::Left ? 1 : -1);
      return true;
    }
    if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
      if (!view.lost) switchAgent(swipe == MappedInputManager::SwipeDir::Up ? 1 : -1);
      return true;
    }
    int tx = 0, ty = 0;
    if (mappedInput.wasScreenTapped(tx, ty)) {
      int index = -1;
      switch (agentui::hitFocus(geo, view, tx, ty, &index)) {
        case FocusHit::Tab:
          if (index >= 0 && index < geo.tabCount) showLeaf(geo.tabLeaf[index]);
          return true;
        case FocusHit::Pill:
          switchRequest(1);
          return true;
        case FocusHit::QuestionPill:
          nextQuestion(true);
          return true;
        case FocusHit::Content:
          openReview();
          return true;
        default:
          break;  // the buttons act through the hold below
      }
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
      feedback = nullptr;        // a refusal shows until the next press
      return true;
    case AgentHold::Event::Armed:
      // Held long enough: a buzz says let go to send, saving the panel a refresh; without one the
      // button inverts instead (one repaint).
      if (!AgentHold::armedCue()) {
        refresh();
        repaint();
      }
      return true;
    case AgentHold::Event::Up: {
      // A finger that slid off the button (or swiped) sends nothing.
      const Button* button = selected < buttonCount ? &buttons[selected] : nullptr;
      const Button pressed = button ? *button : Button{};
      if (button && hold.onTarget() && activate(*button, hold.heldMs())) return true;
      feedbackAct = selected;
      refresh();
      // A pick in a form moves on to the next question.
      if (button && hold.onTarget() && advanceAfterPick(pressed)) return true;
      repaintAfterActivate();
      return true;
    }
  }
  return true;
}

void AgentDetailActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  agentui::drawFocus(canvas, geo, view);
  // Black tabs at the side keys while they turn leaves.
  if (geo.tabCount > 1 && !view.lost) agentscreens::drawSideTabs(renderer);
  agentscreens::present(renderer, "focus", started, !presented);
  presented = true;
}
#endif
