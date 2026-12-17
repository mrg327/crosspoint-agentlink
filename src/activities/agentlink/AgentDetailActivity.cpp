#if defined(CROSSPOINT_AGENTLINK)
#include "AgentDetailActivity.h"

#include <AgentLink/Link.h>
#include <AgentUi/Text.h>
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
#include "agentlink/AgentDay.h"
#include "agentlink/AgentLinkService.h"

using agentlink::Attention;
using agentlink::Link;
using agentui::FocusAct;
using agentui::FocusHit;
using agentui::FocusLeaf;

namespace {
uint32_t labelHash(const char* label) {
  agentlink::Fnv h;
  h.add(label);
  return h.value();
}

const agentlink::Session* sessionOf(const agentlink::Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}

agentscreens::Box fromUi(const agentui::Box& b) { return agentscreens::Box{b.x, b.y, b.w, b.h}; }

// A call's kind in a word, for Details' foot line.
const char* kindWord(const uint16_t node) {
  switch (agentlink::graphKind(node)) {
    case agentui::KIND_READ:
      return tr(STR_AGENTS_READ);
    case agentui::KIND_EDIT:
      return tr(STR_AGENTS_EDIT);
    case agentui::KIND_SHELL:
      return tr(STR_AGENTS_RUN);
    case agentui::KIND_SEARCH:
      return tr(STR_SEARCH);
    case agentui::KIND_WEB:
      return tr(STR_AGENTS_WEB);
    case agentui::KIND_AGENT:
      return tr(STR_AGENTS_SUB_AGENT);
    case agentui::KIND_ASK:
      return "?";
    case agentui::KIND_PLAN:
      return tr(STR_AGENTS_PLAN);
    case agentui::KIND_GIT:
      return tr(STR_AGENTS_GIT);
    case agentui::KIND_TEST:
      return tr(STR_AGENTS_TESTS);
    case agentui::KIND_MCP:
      return tr(STR_AGENTS_MCP);
    default:
      return tr(STR_AGENTS_OTHER);
  }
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
  // Opened by the user (or for a sel, which view() does not echo): the other devices follow.
  if (!requestOnly) {
    if (Link* link = agentlinksvc::link()) link->view(sid);
  }
  // It opens on the Request leaf when the agent has a waiting request, otherwise on Now.
  leaf = rid ? FocusLeaf::Request : FocusLeaf::Now;
  if (!restorePicks()) applyDefaultPicks();
  refresh();
  // A review body on its way: the first paint waits for it a moment (one refresh instead of two).
  if (view.hasRequest && view.loading) {
    openWaitUntil = millis() + OPEN_WAIT_MS;
    if (openWaitUntil == 0) openWaitUntil = 1;
    return;
  }
  repaint();
}

void AgentDetailActivity::onExit() {
  agentscreens::leaving(renderer);
  Activity::onExit();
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
    dropHold();                 // a finger on the Now leaf's bar is not on this request's answers
    closeSheet();               // the Now leaf's sheet is not this request's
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
  // Each button's label goes straight to its act in the view (the button keeps only its hash).
  const auto add = [this](const Kind kind, const char* label, const uint16_t hold, const uint8_t ba = 0,
                          const uint8_t bb = 0) {
    if (buttonCount >= static_cast<int>(MAX_BUTTONS)) return;
    agentui::FocusActView& act = view.acts[buttonCount];
    Button& b = buttons[buttonCount++];
    b = Button{};
    b.kind = kind;
    b.a = ba;
    b.b = bb;
    b.holdMs = hold;
    b.rid = rid;
    b.sid = sid;
    b.label = labelHash(label);
    agentui::cutAtWord(label, act.label, sizeof(act.label));
  };

  if (a && leaf == FocusLeaf::Request) {
    if (a->questionCount > 0) {
      // Typed (Text/Number, and Choice/Bool's "Other") answers need a daemon that keeps drafts
      // (proto 0.32); an older one answers picks only.
      const bool typedOk = link->peerMinor() >= agentlink::QUESTIONS_MINOR;
      const agentlink::AnswerDraft* draft = typedOk ? link->answerDraft(a->rid) : nullptr;
      bool complete = true;
      for (uint8_t q = 0; q < a->questionCount; ++q) {
        const agentlink::Question& qu = a->questions[q];
        const bool hasDraft = draft && (draft->mask & (1u << q)) != 0;
        for (uint8_t o = 0; o < qu.optCount; ++o) add(Kind::Toggle, qu.opts[o], 0, q, o);
        if (qu.typedOnly()) {
          // Text/Number: a box with the draft, else dt (the daemon's suggestion), else a hint.
          const char* shown = !typedOk        ? tr(STR_AGENTS_ANSWER_ON_PC)
                              : hasDraft      ? draft->preview[q]
                              : qu.defText[0] ? qu.defText
                                              : tr(STR_AGENTS_TYPE);
          add(Kind::Answer, shown, 0, q);
          buttons[buttonCount - 1].off = !typedOk;
          complete &= hasDraft;
        } else {
          complete &= picks[q] != 0 || (qu.other && hasDraft);
          if (qu.other && typedOk) {
            // A draft answers the question only while no option is picked (picking one locally
            // clears the typed choice -- it is just not sent, the daemon still has it).
            // Whole here; add() cuts it to the act with an ellipsis.
            char label[agentlink::DRAFT_PREVIEW_MAX + 32];
            if (hasDraft && picks[q] == 0) {
              snprintf(label, sizeof(label), "%s: %s", tr(STR_AGENTS_OTHER), draft->preview[q]);
            } else {
              snprintf(label, sizeof(label), "%s", tr(STR_AGENTS_OTHER));
            }
            add(Kind::Answer, label, 0, q);
          }
        }
      }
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
        buttons[buttonCount - 1].rule = Link::ruleHash(a->rule, a->ruleScope, a->ruleWide);
      }
    }
    if (a->offers(AL_ACTION_ACK)) add(Kind::Dismiss, tr(STR_AGENTS_DISMISS), 0);
    if (a->offers(AL_ACTION_FOCUS)) add(Kind::Focus, tr(STR_AGENTS_OPEN_ON_PC), 0);
    // Review sends nothing: it opens the request's body or whole text.
    if (reviewable()) add(Kind::Review, tr(STR_AGENTS_REVIEW), 0);
    // More opens the sheet, last, when the sheet has a row.
    bool rows = false;
    for (int i = 0; i < buttonCount; ++i) rows = rows || onSheet(buttons[i]);
    if (rows) add(Kind::More, "", 0);
  } else {
    if (!a) rid = 0;
    lm = s ? s->lm : 0;
    // Privacy meta: the daemon says a message exists (ll) but sends no text, and refuses the fetch.
    cardInert = lm != 0 && (!s || s->lp[0] == '\0');
  }
  // The Trail: a daemon that serves graphs, an agent that is not a job.
  const bool trail = !requestOnly && s && s->agent != AL_AGENT_SHELL && link->peerMinor() >= agentlink::GRAPH_MINOR;
  if (leaf == FocusLeaf::Trail && !trail) leaf = FocusLeaf::Now;
  const bool requestShown = a && leaf == FocusLeaf::Request;
  const agentlink::Graph* graph = link->graph().sid == sid ? &link->graph() : nullptr;

  // The view: the shell, the leaves and the board as acts, at the same indexes.
  agentui::FocusView& v = view;
  v.paged = !requestOnly;
  v.lost = agentscreens::linkLost();
  v.battery = static_cast<int8_t>((std::min<int>(powerManager.getBatteryPercentage(), 100) + 12) / 25);
  v.pcWord = tr(STR_AGENTS_ANSWER_ON_PC);
  v.handed = handedUntil != 0;
  v.waitCount = static_cast<uint8_t>(std::min<size_t>(m.attentionCount(), 255));
  v.waitIndex = 0;
  if (a) {
    for (size_t i = 0; i < m.attentionCount(); ++i) {
      if (m.attention(i).rid == a->rid) v.waitIndex = static_cast<uint8_t>(i + 1);
    }
  }
  if (s) {
    agentui::focusNowFrom(*s, a != nullptr, link->unixNow(), link->privacy(), v, graph);
  } else {
    // A request whose session the reader does not hold: its title names the screen.
    const char* name = a && a->title[0] ? a->title : tr(STR_AGENTS);
    agentlink::copyText(v.name, sizeof(v.name), name, strlen(name));
    v.state = a ? agentui::State::Wait : agentui::State::Idle;
    v.age[0] = '\0';
    v.summary[0] = '\0';
    v.preview[0] = '\0';
    v.lm = 0;
    v.cardInert = false;
    v.working = false;
    v.qd[0] = '\0';
    v.rpCount = 0;
    v.graphIn = false;
    v.nodeCount = 0;
  }
  v.trail = trail;
  if (!v.name[0] && a) agentlink::copyText(v.name, sizeof(v.name), a->title, strlen(a->title));
  // The sheet: open over a request or the Now leaf with the link up, never over Details or over a
  // request that is gone. focusRequestFrom closes it when the request or its rule changed under it,
  // and any hold on it drops.
  if (v.lost || leaf == FocusLeaf::Trail || (leaf == FocusLeaf::Request && !requestShown)) closeSheet();
  v.sheet = sheetOpen;
  if (a) {
    agentui::focusRequestFrom(*a, s, &d, link->privacy(), millis(), link->unixNow(), v, reviewGone);
    if (sheetOpen && !v.sheet) {
      closeSheet();
      dropHold();
    }
  } else {
    v.hasRequest = false;
    v.rid = 0;
    v.leftS = 0;
  }
  v.leaf = a || leaf != FocusLeaf::Request ? leaf : FocusLeaf::Now;
  if (!requestShown) {
    // The Now leaf's acts make its board, one button each; the Trail has none.
    agentui::FocusNowCaps caps;
    caps.canType = agentscreens::canType(*link, sid);
    caps.types = link->repliesOffered();
    caps.evicts = link->curateOffered();
    if (v.leaf == FocusLeaf::Trail || !s) {
      v.actCount = 0;
    } else {
      agentui::focusNowActs(v, caps);
    }
    buttonCount = 0;
    for (int i = 0; i < v.actCount && buttonCount < static_cast<int>(MAX_BUTTONS); ++i) {
      Button& b = buttons[buttonCount++];
      b = Button{};
      b.kind = v.acts[i].act == FocusAct::More ? Kind::More : Kind::Now;
      b.a = static_cast<uint8_t>(i);
      b.b = static_cast<uint8_t>(v.acts[i].act);
      b.off = v.acts[i].off;
      b.holdMs = agentui::focusCommand(v, i).holdMs;
      b.sid = sid;
      b.label = labelHash(v.acts[i].label);
      // The bar's word under each mark (the user test could not guess the marks).
      const char* word = nullptr;
      switch (v.acts[i].act) {
        case FocusAct::Keys:
          word = tr(STR_AGENTS_TYPE);
          break;
        case FocusAct::Rerun:
          word = tr(STR_AGENTS_RUN_AGAIN);
          break;
        case FocusAct::Evict:
          word = tr(STR_AGENTS_EVICT);
          break;
        case FocusAct::OnPc:
          word = tr(STR_AGENTS_ON_PC);
          break;
        case FocusAct::Stop:
          word = tr(STR_AGENTS_STOP);
          break;
        case FocusAct::Bell:
          word = tr(STR_AGENTS_NOTIFY);  // on: the row's frame and check
          break;
        case FocusAct::Snooze:
          word = tr(STR_AGENTS_SNOOZE);
          break;
        default:
          break;
      }
      if (word) agentlink::copyText(v.acts[i].label, sizeof(v.acts[i].label), word, strlen(word));
    }
    v.trailSel = trailSel < v.nodeCount ? trailSel : -1;
    v.trailWord = v.trailSel >= 0 ? kindWord(v.nodes[v.trailSel]) : nullptr;
  }
  if (selected >= buttonCount) selected = buttonCount > 0 ? buttonCount - 1 : 0;
  if (requestShown) v.actCount = static_cast<uint8_t>(buttonCount);
  for (int i = 0; requestShown && i < buttonCount; ++i) {
    const Button& b = buttons[i];
    agentui::FocusActView& out = v.acts[i];
    // The label add() left here stays where the act shows it.
    agentui::FocusActView fresh;
    if (b.kind == Kind::Option || b.kind == Kind::Toggle || b.kind == Kind::Answer || onSheet(b)) {
      memcpy(fresh.label, out.label, sizeof(fresh.label));
    }
    out = fresh;
    out.a = b.a;
    out.b = b.b;
    out.holdMs = b.holdMs;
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
      case Kind::Answer: {
        out.act = FocusAct::Answer;
        const agentlink::AnswerDraft* draft = link->answerDraft(rid);
        const bool hasDraft = draft && b.a < agentlink::MAX_QUESTIONS && (draft->mask & (1u << b.a)) != 0;
        bool hasOption = false;
        for (int j = 0; j < buttonCount; ++j) {
          hasOption = hasOption || (buttons[j].kind == Kind::Toggle && buttons[j].a == b.a);
        }
        // With sibling options (Other): the draft is the answer only while none of them is picked.
        out.picked = hasOption ? (b.a < agentlink::MAX_QUESTIONS && picks[b.a] == 0 && hasDraft) : hasDraft;
        break;
      }
      case Kind::Send:
        out.act = FocusAct::Send;
        break;
      case Kind::Dismiss:
        out.act = FocusAct::Dismiss;
        break;
      case Kind::Focus:
        out.act = FocusAct::OnPc;
        break;
      case Kind::Review:
        out.act = FocusAct::Review;
        break;
      case Kind::More:
        out.act = FocusAct::More;
        break;
      case Kind::Now:
        break;  // the Now leaf's own acts
    }
  }
  v.selected = mappedInput.hasTouch() ? -1 : static_cast<int8_t>(selected);
  v.holdHint = -1;
  for (int i = 0; shortPress && i < buttonCount; ++i) {
    if (sameButton(buttons[i], shortPressed)) v.holdHint = static_cast<int8_t>(i);
  }
  v.armed = hold.armed() && selected < buttonCount ? static_cast<int8_t>(selected) : -1;
  const bool refused = feedback == tr(STR_AGENTS_REFUSED) && feedbackAct >= 0 && feedbackAct < buttonCount;
  v.refused = refused ? static_cast<int8_t>(feedbackAct) : -1;
  agentlink::copyText(v.reason, sizeof(v.reason), refused ? feedbackMsg : "", refused ? strlen(feedbackMsg) : 0);
  v.holdText = v.holdHint >= 0 ? tr(STR_AGENTS_HOLD_HINT) : nullptr;
  v.ruleLong = tr(STR_AGENTS_RULE_TOO_LONG);
  v.sheet = sheetOpen;
  v.sheetRow = sheetOpen ? sheetRow : -1;
}

// The acts the sheet holds: on a request Always, Answer on the PC, Read it all, and Dismiss beside
// Deny; on the Now leaf Open on the PC, Notify when done, Snooze, Run again and Remove from this reader.
bool AgentDetailActivity::onSheet(const Button& button) const {
  if (button.kind == Kind::Now) return agentui::focusSheetAct(static_cast<FocusAct>(button.b));
  if (button.kind == Kind::Always || button.kind == Kind::Focus || button.kind == Kind::Review) return true;
  if (button.kind != Kind::Dismiss) return false;
  for (int i = 0; i < buttonCount; ++i) {
    if (buttons[i].kind == Kind::Deny) return true;
  }
  return false;
}

void AgentDetailActivity::closeSheet() {
  sheetOpen = false;
  sheetRow = -1;
}

// Lays out the view and indexes its content box with the panel's metrics.
void AgentDetailActivity::layout() {
  const agentscreens::Box a = agentscreens::screenArea(renderer);
  agentui::layoutFocus(agentui::Box{a.x, a.y, a.w, a.h}, view, geo);
  GfxCanvas canvas(renderer);
  if (!geo.text.empty()) agentui::indexFocusExcerpt(canvas, geo.text.w, view.excerpt);
  // A standing rule is saved only when the row shows it whole (audit P0-4); otherwise Always is off.
  agentui::fitFocusRule(canvas, geo, view);
  if (view.ruleLocked) {
    for (int i = 0; i < buttonCount; ++i) {
      if (buttons[i].kind == Kind::Always) buttons[i].off = true;
    }
  }
  // The side keys' frame on the sheet is the button Confirm acts on.
  if (view.sheet && sheetRow >= 0 && sheetRow < geo.sheet.count && geo.sheetAct[sheetRow] >= 0) {
    selected = geo.sheetAct[sheetRow];
  } else if (selected < buttonCount && geo.acts[selected].empty() && buttons[selected].kind != Kind::Toggle &&
             buttons[selected].kind != Kind::Answer) {
    // The sheet closed over the button Confirm was on: the first one shown instead.
    for (int i = 0; i < buttonCount; ++i) {
      if (!geo.acts[i].empty()) {
        selected = i;
        break;
      }
    }
  }
  // What a touch would act on, as laid out now.
  agentlink::Fnv h;
  // The layout's own (the sheet open or not among it), then what each button sends.
  h.add(agentui::focusBoardHash(geo, view));
  h.add(sid);
  h.add(static_cast<uint32_t>(buttonCount));
  for (int i = 0; i < buttonCount; ++i) {
    const Button& b = buttons[i];
    h.byte(static_cast<uint8_t>(b.kind));
    h.byte(b.a);
    h.byte(b.b);
    h.byte(b.off ? 1 : 0);
    h.add(static_cast<uint32_t>(b.holdMs));
    h.add(b.rid);
    h.add(b.rule);
    h.add(b.label);
  }
  boardNow = h.value();
}

bool AgentDetailActivity::touchLive() const { return boardNow == boardShown && guard.live(millis()); }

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
// nothing changed (a repeated early release: its hint already shows), paints nothing.
void AgentDetailActivity::repaintAfterActivate() {
  if (pendingCmd) {
    foldUntil = millis() + (agentlinksvc::transport() == agentlink::Transport::Ble ? CMD_FOLD_BLE_MS : CMD_FOLD_MS);
    if (foldUntil == 0) foldUntil = 1;
    return;
  }
  hashScreen();
  if (wantAll == shownAll) return;
  repaint();
}

void AgentDetailActivity::repaint() {
  foldUntil = 0;
  effectCmd = agentui::FocusCmd::None;
  openWaitUntil = 0;  // whatever painted first, the open wait is over
  hashScreen();
  shownAll = wantAll;
  gate.show(wantUrgent, wantAll, millis());
  if (boardNow != boardShown) {
    boardShown = boardNow;
    guard.arm();  // the answers moved: no touch on them until this paint is on the panel
  }
  LOG_INF("ALINK", "focus repaint: leaf %s rid %u acts %u",
          view.leaf == FocusLeaf::Request ? "request" : (view.leaf == FocusLeaf::Trail ? "trail" : "now"),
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

void AgentDetailActivity::openAnswerKeys(const uint8_t qi) {
  auto screen = makeUniqueNoThrow<AgentKeysActivity>(renderer, mappedInput, sid, rid, qi);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: keyboard screen (%u bytes)", static_cast<unsigned>(sizeof(AgentKeysActivity)));
    return;
  }
  startActivityForResult(std::move(screen), [this, qi](const ActivityResult&) {
    // A typed Other answer replaces the question's picks (a df pick would otherwise win at Submit).
    const Link* l = agentlinksvc::link();
    const agentlink::AnswerDraft* draft = l ? l->answerDraft(rid) : nullptr;
    if (draft && qi < agentlink::MAX_QUESTIONS && (draft->mask & (1u << qi)) != 0) {
      picks[qi] = 0;
      keepPicks();
    }
    returned();
  });
}

void AgentDetailActivity::returned() {
  // The activity manager repaints this screen now; mark what it will show. The screen opened may
  // have fetched into the link's one detail buffer: fetch ours again when it is gone.
  // Answered from Review (or on the PC meanwhile): the next request, or back, without first painting
  // the answered one (audit P1-5).
  const Link* link = agentlinksvc::link();
  if (link && rid && !link->model().attentionFor(rid) && (leaf == FocusLeaf::Request || requestOnly)) {
    pendingCmd = 0;
    if (!switchRequest(1)) finish();
    return;
  }
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  reviewRequested = false;
  detailRequested = false;
  refresh();
  hashScreen();
  shownAll = wantAll;
  gate.show(wantUrgent, wantAll, millis());
  boardShown = boardNow;
  guard.arm();
}

bool AgentDetailActivity::activate(const Button& button, const uint32_t heldMs) {
  Link* link = agentlinksvc::link();
  if (!link) return false;
  if (button.off) return false;
  // The Now leaf: what the act sends (one command each), or the screen it opens.
  const agentui::FocusCommand now =
      button.kind == Kind::Now ? agentui::focusCommand(view, button.a) : agentui::FocusCommand{};
  if (button.kind == Kind::Now) {
    if (now.cmd == agentui::FocusCmd::None) return false;
    if (now.cmd == agentui::FocusCmd::OpenMessage) {
      openMessage();
      return true;
    }
    if (now.cmd == agentui::FocusCmd::OpenKeys) {
      openKeys();
      return true;
    }
  }
  if (button.kind == Kind::More) {
    // The sheet, in one fast refresh; its rows take no press until it is on the panel and settled
    // (the board changed: the touch guard).
    sheetOpen = true;
    sheetRow = -1;
    feedback = nullptr;
    feedbackMsg[0] = '\0';
    return false;
  }
  if (button.kind == Kind::Review) {
    closeSheet();
    openReview();
    return true;
  }
  if (button.kind == Kind::Answer) {
    // Opens the answer keyboard; Done keeps the draft there and comes back (no hold, no picks sent).
    closeSheet();
    openAnswerKeys(button.a);
    return true;
  }
  if (button.holdMs && heldMs < button.holdMs) {
    // Let go too early: nothing is sent. Its hold mark shows inverted and, on a request, the row
    // under the answers says to hold (one repaint).
    feedback = tr(STR_AGENTS_HOLD);
    feedbackMsg[0] = '\0';
    shortPress = true;
    shortPressed = button;
    return false;
  }
  shortPress = false;
  // Its row acted: the result shows on the page. A toggle (Notify, Snooze) stays on the sheet, where
  // its row shows it.
  if (onSheet(button) && now.cmd != agentui::FocusCmd::NotifyOn && now.cmd != agentui::FocusCmd::NotifyOff &&
      now.cmd != agentui::FocusCmd::Snooze) {
    closeSheet();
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
      const agentlink::AnswerDraft* draft = link->answerDraft(rid);
      uint8_t sendPicks[agentlink::MAX_QUESTIONS];
      memcpy(sendPicks, picks, sizeof(sendPicks));
      uint8_t typedMask = 0;
      for (uint8_t q = 0; q < a->questionCount && q < agentlink::MAX_QUESTIONS; ++q) {
        const bool hasDraft = draft && (draft->mask & (1u << q)) != 0;
        if (sendPicks[q] != 0) continue;  // a pick always wins over a draft (Other, locally cleared)
        if (hasDraft) typedMask |= static_cast<uint8_t>(1u << q);
      }
      id = link->answer(rid, sendPicks, a->questionCount, heldMs, typedMask);
      break;
    }
    case Kind::Dismiss:
      id = link->ack(sid);
      break;
    case Kind::Focus:
      id = link->focus(sid, rid);
      handedCmd = id;
      break;
    case Kind::Review:
    case Kind::More:
      break;  // opened above
    case Kind::Now:
      switch (now.cmd) {
        case agentui::FocusCmd::Focus:
          id = link->focus(sid, rid);
          handedCmd = id;
          break;
        case agentui::FocusCmd::Cancel:
          id = link->cancel(sid, heldMs);
          break;
        case agentui::FocusCmd::NotifyOn:
        case agentui::FocusCmd::NotifyOff:
          id = link->notifyDone(sid, now.cmd == agentui::FocusCmd::NotifyOn);
          break;
        case agentui::FocusCmd::Snooze:
          id = link->snooze(sid, now.arg);
          effectSnooze = now.arg != 0;
          break;
        case agentui::FocusCmd::Unqueue:
          id = link->unqueue(sid);
          break;
        case agentui::FocusCmd::TypeReply:
          id = link->typeReply(sid, now.arg);
          break;
        case agentui::FocusCmd::Rerun:
          id = link->rerun(sid, heldMs);
          break;
        case agentui::FocusCmd::Evict:
          id = link->evict(sid);
          if (id) {
            // Off this reader's list: back to the Deck, which drops it with the daemon's gone.
            LOG_INF("ALINK", "cmd %u sent: evict sid %u", static_cast<unsigned>(id), static_cast<unsigned>(sid));
            finish();
            return true;
          }
          break;
        default:
          break;  // opened above
      }
      break;
  }
  pendingCmd = id;
  sentNow = button.kind == Kind::Now && id ? now.cmd : agentui::FocusCmd::None;
  // An answer to the request: once accepted its clear closes the screen. Not the agent's own commands.
  pendingAnswers = button.kind != Kind::Focus && button.kind != Kind::Now && button.kind != Kind::More;
  // An answer sent from the reader: Blot is happy on the next paint that shows him (FUN.md).
  const bool answered = button.kind == Kind::Approve || button.kind == Kind::Always || button.kind == Kind::Deny ||
                        button.kind == Kind::Option || button.kind == Kind::Send;
  if (id && answered) agentday::petThank();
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
  dropHold();
  closeSheet();
  keepPicks();
  rid = a.rid;
  sid = a.sid;
  memset(picks, 0, sizeof(picks));
  advanceAt = 0;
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
  }
  if (!restorePicks()) applyDefaultPicks();
  {
    RenderLock lock(*this);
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
  trailSel = -1;
  int at = -1;
  for (int i = 0; i < n; ++i) {
    if (m.session(order[i]).sid == sid) at = i;
  }
  const int next = at < 0 ? 0 : ((at + step) % n + n) % n;
  if (next == at) return false;
  showAgent(m.session(order[next]).sid);
  agentlinksvc::link()->view(sid);  // the user's own pick: the other devices follow (proto 0.34)
  return true;
}

void AgentDetailActivity::showAgent(const uint32_t to) {
  const agentlink::Model& m = agentlinksvc::link()->model();
  dropHold();
  closeSheet();
  sid = to;
  const Attention* a = m.attentionForSession(sid);
  rid = a ? a->rid : 0;
  leaf = rid ? FocusLeaf::Request : FocusLeaf::Now;
  graphAskedAt = 0;
  refusedUntil = 0;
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
  }
  if (!restorePicks()) applyDefaultPicks();
  {
    RenderLock lock(*this);
    rebuild();
    layout();
  }
  repaint();
}

void AgentDetailActivity::showLeaf(const FocusLeaf to) {
  if (to == leaf || (to == FocusLeaf::Request && rid == 0) || (to == FocusLeaf::Trail && !view.trail) || requestOnly) {
    return;
  }
  dropHold();
  closeSheet();
  trailSel = -1;
  leaf = to;
  selected = 0;
  feedback = nullptr;
  feedbackMsg[0] = '\0';
  refusedUntil = 0;
  refresh();
  // Details asks for its graph as it opens.
  if (to == FocusLeaf::Trail && askGraph(true)) return;
  repaint();
}

void AgentDetailActivity::turnLeaf(const int step) {
  // The pages shown, in their order: step from the one shown, wrapping.
  const int n = geo.pageCount;
  if (n < 2 || geo.page < 0) return;
  const int next = ((geo.page + step) % n + n) % n;
  showLeaf(geo.pageLeaf[next]);
}

// The side keys move the sheet's frame over its rows that act, wrapping.
bool AgentDetailActivity::moveSheetRow(const int step) {
  const int n = geo.sheet.count;
  if (!sheetOpen || n == 0) return false;
  int to = sheetRow < 0 ? (step > 0 ? -1 : 0) : sheetRow;
  for (int k = 0; k < n; ++k) {
    to = ((to + step) % n + n) % n;
    const int i = geo.sheetAct[to];
    if (i >= 0 && i < buttonCount && !buttons[i].off) break;
  }
  sheetRow = static_cast<int8_t>(to);
  {
    RenderLock lock(*this);
    rebuild();
    layout();
  }
  repaint();
  return true;
}

bool AgentDetailActivity::askGraph(const bool opening) {
  Link* link = agentlinksvc::link();
  if (!link || link->peerMinor() < agentlink::GRAPH_MINOR) return false;
  const agentlink::Session* s = sessionOf(link->model(), sid);
  if (!s || s->agent == AL_AGENT_SHELL) return false;
  const unsigned long now = millis();
  if (!opening) {
    if (graphAskedAt && s->n == graphAskedN && link->graph().sid == sid) return false;
    if (graphAskedAt && now - graphAskedAt < GRAPH_EVERY_MS) return false;
  }
  graphAskedVer = link->graphVersion();
  if (link->fetchGraph(sid) == 0) return false;
  LOG_INF("ALINK", "focus graph: sid %u n %u", static_cast<unsigned>(sid), static_cast<unsigned>(s->n));
  graphAskedAt = now ? now : 1;
  graphAskedN = s->n;
  graphWaitUntil = now + GRAPH_WAIT_MS;
  if (graphWaitUntil == 0) graphWaitUntil = 1;
  return true;
}

void AgentDetailActivity::waitForGraph() {
  const Link* link = agentlinksvc::link();
  const bool in = link && link->graphVersion() != graphAskedVer;
  if (!in && static_cast<long>(millis() - graphWaitUntil) < 0) return;
  graphWaitUntil = 0;
  refresh();
  repaint();
}

void AgentDetailActivity::touchedLeaf() {
  if (askGraph(false)) return;  // painted once the graph is in
  refresh();
  hashScreen();
  if (wantAll != shownAll) repaint();
}

namespace {
// A form's picks outlive its screen: Back, a swipe or another request, and coming back to it finds
// them (the user test lost its answers). Two forms are kept; a new one takes the older place.
struct FormMemo {
  uint32_t rid = 0;
  uint8_t qIndex = 0;
  uint8_t picks[agentlink::MAX_QUESTIONS] = {};
};
FormMemo formMemo[2];
uint8_t formMemoNext = 0;
}  // namespace

void AgentDetailActivity::keepPicks() {
  if (!rid || view.qCount < 2) return;
  FormMemo* m = nullptr;
  for (FormMemo& k : formMemo) {
    if (k.rid == rid) m = &k;
  }
  if (!m) {
    m = &formMemo[formMemoNext];
    formMemoNext = static_cast<uint8_t>((formMemoNext + 1) % 2);
  }
  m->rid = rid;
  m->qIndex = view.qIndex;
  memcpy(m->picks, picks, sizeof(picks));
}

bool AgentDetailActivity::restorePicks() {
  for (const FormMemo& k : formMemo) {
    if (k.rid != rid || !rid) continue;
    memcpy(picks, k.picks, sizeof(picks));
    RenderLock lock(*this);
    view.qIndex = k.qIndex;
    return true;
  }
  return false;
}

void AgentDetailActivity::applyDefaultPicks() {
  const Link* link = agentlinksvc::link();
  const Attention* a = link && rid ? link->model().attentionFor(rid) : nullptr;
  if (!a) return;
  for (uint8_t q = 0; q < a->questionCount && q < agentlink::MAX_QUESTIONS; ++q) {
    const agentlink::Question& qu = a->questions[q];
    // Text and Number are answered on the keyboard only: df never auto-fills their draft.
    if (!qu.typedOnly()) picks[q] = static_cast<uint8_t>(qu.defPicks & ((1u << qu.optCount) - 1));
  }
}

bool AgentDetailActivity::goToQuestion(const int to) {
  {
    RenderLock lock(*this);
    view.qIndex = static_cast<uint8_t>(to);
    // Confirm moves on with the screen: the new question's first pick (or its Answer, Text/Number
    // has none), on the summary, Send.
    for (int i = 0; i < buttonCount; ++i) {
      if (((buttons[i].kind == Kind::Toggle || buttons[i].kind == Kind::Answer) && buttons[i].a == view.qIndex) ||
          (buttons[i].kind == Kind::Send && view.qIndex == view.qCount)) {
        selected = i;
        break;
      }
    }
    rebuild();
    layout();
  }
  keepPicks();
  repaint();
  return true;
}

bool AgentDetailActivity::nextQuestion(const bool wrap) {
  if (view.qCount < 2) return false;
  // The questions, then the summary with Send.
  const int pages = view.qCount + 1;
  const int next = view.qIndex + 1;
  if (next >= pages && !wrap) return false;
  return goToQuestion(next % pages);
}

bool AgentDetailActivity::prevQuestion() {
  if (view.qCount < 2 || view.qIndex == 0 || leaf != FocusLeaf::Request || !rid) return false;
  advanceAt = 0;
  return goToQuestion(view.qIndex - 1);
}

bool AgentDetailActivity::advanceAfterPick(const Button& pressed) {
  if (pressed.kind != Kind::Toggle) return false;
  const Link* link = agentlinksvc::link();
  const Attention* a = link && rid ? link->model().attentionFor(rid) : nullptr;
  keepPicks();
  // The pick shows first (the user test saw the next question with no sign of its choice), then the
  // next question, or the summary, PICK_ECHO_MS later.
  if (a && pressed.a < a->questionCount && !a->questions[pressed.a].multi && view.qCount > 1) {
    advanceAt = millis() + PICK_ECHO_MS;
    if (advanceAt == 0) advanceAt = 1;
  }
  return false;
}

bool AgentDetailActivity::followSel(Link& link) {
  const uint32_t to = link.followPending();
  if (to == 0) return false;
  if (to == sid) {
    link.followDone();
    return false;
  }
  // Not while the user is on a request or in the middle of an act; the sel waits (PROTOCOL.md §6k).
  const bool busy = requestOnly || hold.active() || pendingCmd || pendingAnswers || handedCmd ||
                    (rid != 0 && leaf == FocusLeaf::Request);
  if (busy || !link.model().find(to)) return false;
  link.followDone();
  trailSel = -1;
  showAgent(to);
  return true;
}

void AgentDetailActivity::loop() {
  Link* link = agentlinksvc::link();
  if (!link) {
    finish();  // USB gone
    return;
  }
  if (handedUntil) {
    // Open on PC went through: the PC shows until HANDED_MS is up or a tap or key skips it.
    int tx = 0, ty = 0;
    const bool skip = mappedInput.wasScreenTapped(tx, ty) ||
                      mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
                      mappedInput.wasReleased(MappedInputManager::Button::Back);
    if (!skip && static_cast<long>(millis() - handedUntil) < 0) return;
    handedUntil = 0;
    if (rid && !link->model().attentionFor(rid) && (leaf == FocusLeaf::Request || requestOnly)) {
      if (!switchRequest(1)) finish();
      return;
    }
    refresh();
    repaint();
    return;
  }
  if (followSel(*link)) return;
  if (advanceAt && static_cast<long>(millis() - advanceAt) >= 0) {
    advanceAt = 0;
    if (!hold.active() && leaf == FocusLeaf::Request && nextQuestion(false)) return;
  }
  if (requestOnly && rid == 0 && !handedCmd) {
    finish();
    return;
  }
  // The request was answered here or on the PC, or it expired: the next one, or back. On the Now
  // leaf the agent stays in view and its Request tab goes. Handed to the PC: after its showing.
  if (rid && !handedCmd && !link->model().attentionFor(rid)) {
    pendingCmd = 0;
    if (leaf == FocusLeaf::Request || pendingAnswers) {
      if (!switchRequest(1)) finish();
      return;
    }
    dropHold();
    rid = 0;
    refresh();
    hashScreen();
  }
  const agentlink::CmdOutcome& out = link->lastOutcome();
  if (pendingCmd && out.id == pendingCmd) {
    pendingCmd = 0;
    LOG_INF("ALINK", "cmd %u %s: %s", static_cast<unsigned>(out.id), out.ok ? "ok" : "refused", out.msg);
    if (handedCmd == out.id) {
      handedCmd = 0;
      if (out.ok) {
        handedUntil = millis() + HANDED_MS;
        if (handedUntil == 0) handedUntil = 1;
        sentNow = agentui::FocusCmd::None;
        refresh();
        repaint();
        return;
      }
    }
    feedback = out.ok ? tr(STR_AGENTS_DONE) : tr(STR_AGENTS_REFUSED);
    if (out.ok) {
      feedbackMsg[0] = '\0';
    } else {
      snprintf(feedbackMsg, sizeof(feedbackMsg), "%s", out.msg);
      refusedUntil = millis() + REFUSED_MS;
      if (refusedUntil == 0) refusedUntil = 1;
      // A refused answer: the daemon names the question still wrong; turn the form to it.
      if (out.qi < view.qCount) goToQuestion(out.qi);
    }
    scannedVersion = 0;  // rebuild below
    const agentui::FocusCmd sent = sentNow;
    sentNow = agentui::FocusCmd::None;
    if (out.ok && pendingAnswers && rid) {
      // Accepted: the clear follows at once and closes the screen; paint only if it is late.
      foldUntil = millis() + ANSWER_CLEAR_MS;
      if (foldUntil == 0) foldUntil = 1;
    } else if (out.ok && sent != agentui::FocusCmd::None) {
      // A Now command accepted: its effect may come with the next session update. The repaint waits
      // for it (or EFFECT_MS), so the result and the effect show in one refresh.
      refresh();
      effectCmd = sent;
      if (!effectShown()) {
        foldUntil = millis() + EFFECT_MS;
        if (foldUntil == 0) foldUntil = 1;
      } else if (foldUntil) {
        repaint();
      } else {
        effectCmd = agentui::FocusCmd::None;
      }
    } else if (foldUntil) {
      refresh();
      repaint();  // the held repaint, now showing how the command ended
    }
  }
  if (foldUntil && static_cast<long>(millis() - foldUntil) >= 0) {
    refresh();
    repaint();  // no answer yet: the armed button goes back
  }
  if (link->version() != scannedVersion || agentscreens::linkLost() != view.lost) {
    refresh();
    hashScreen();
  } else if (view.leftS && millis() - countdownCheckedAt >= COUNTDOWN_CHECK_MS) {
    // A request's time left counts down: rebuild the view every few seconds. It paints only when
    // the countdown's step changes (the urgent hash).
    countdownCheckedAt = millis();
    refresh();
    hashScreen();
  }
  // An accepted Now command's effect came: the held repaint shows it.
  if (effectCmd != agentui::FocusCmd::None && foldUntil && effectShown()) repaint();
  // A graph that came: into the view, painted with the next repaint (never by itself).
  if (link->graphVersion() != scannedGraph) {
    scannedGraph = link->graphVersion();
    if (!graphWaitUntil) {
      refresh();
      hashScreen();
    }
  }
  if (graphWaitUntil) waitForGraph();
  // A refusal has shown long enough: its cross and reason go.
  if (refusedUntil && !foldUntil && static_cast<long>(millis() - refusedUntil) >= 0) {
    refusedUntil = 0;
    if (feedback == tr(STR_AGENTS_REFUSED)) {
      feedback = nullptr;
      feedbackMsg[0] = '\0';
      refresh();
      repaint();
    }
  }
  if (openWaitUntil) {
    // The first paint: once the review body is in, or after OPEN_WAIT_MS with the path and counts.
    if (view.loading && static_cast<long>(millis() - openWaitUntil) < 0) return;
    openWaitUntil = 0;
    repaint();
  }
  // While a command's result or the request's clear is awaited, its repaint is held (foldUntil).
  // While the graph asked for is awaited, its repaint is held too (graphWaitUntil).
  // Never during a hold: its armed mark must not wait behind a repaint.
  if (!foldUntil && !graphWaitUntil && !hold.active() && gate.due(wantUrgent, wantAll, millis())) repaint();

  if (!hold.active() && agentscreens::wentBack(mappedInput, fromUi(geo.head.back))) {
    // The sheet open: Back closes it and does nothing else.
    if (sheetOpen) {
      closeSheet();
      refresh();
      repaint();
      return;
    }
    // In a form, back goes to the question before, the picks kept (the user test's back gesture
    // closed the request and lost them).
    if (prevQuestion()) return;
    keepPicks();
    finish();
    return;
  }

  if (handleTouch()) return;

  // A key acts only on what is drawn: never on a sheet row while the sheet is closed.
  const Button* button =
      selected < buttonCount && !view.lost && !geo.acts[selected].empty() ? &buttons[selected] : nullptr;
  const AgentHold::Event key = hold.pollKey(mappedInput, button ? selected : -1, button ? button->holdMs : 0, millis());
  if (key == AgentHold::Event::Down) {
    feedback = nullptr;  // a new press ends a refusal's showing
    refusedUntil = 0;
    pressed = button ? *button : Button{};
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
    if (button && !stillPressed(*button)) button = nullptr;  // the board moved under the hold
    const Button was = button ? *button : Button{};
    if (button && activate(*button, hold.heldMs())) return;
    feedbackAct = acted;
    if (was.kind == Kind::More && sheetOpen) sheetRow = 0;  // by key: the frame on its first row
    refresh();
    // A pick in a form moves on to the next question, as by touch.
    if (button && advanceAfterPick(was)) return;
    repaintAfterActivate();
    return;
  }
  if (hold.active()) return;  // no navigation mid-hold

  // Side keys: the previous / next leaf; on the sheet, its rows.
  const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down);
  const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up);
  if (sheetOpen) {
    const bool right = mappedInput.wasReleased(MappedInputManager::Button::Right);
    const bool left = mappedInput.wasReleased(MappedInputManager::Button::Left);
    if (next || prev || right || left) moveSheetRow(next || right ? 1 : -1);
    return;
  }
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
      if ((!geo.acts[to].empty() && !buttons[to].off) || buttons[to].kind == Kind::Toggle ||
          buttons[to].kind == Kind::Answer) {
        break;
      }
    }
    selected = to;
    {
      RenderLock lock(*this);
      if (buttons[to].kind == Kind::Toggle || buttons[to].kind == Kind::Answer) view.qIndex = buttons[to].a;
      rebuild();
      layout();
    }
    repaint();
  }
}

bool AgentDetailActivity::effectShown() const {
  switch (effectCmd) {
    case agentui::FocusCmd::NotifyOn:
      return view.ntf;
    case agentui::FocusCmd::NotifyOff:
      return !view.ntf;
    case agentui::FocusCmd::Unqueue:
      return view.qd[0] == '\0';
    case agentui::FocusCmd::Snooze:
      return view.snoozed == effectSnooze;
    case agentui::FocusCmd::Rerun:
      return view.working;
    default:
      return true;  // nothing on the leaf follows from it
  }
}

bool AgentDetailActivity::sameButton(const Button& x, const Button& y) {
  return x.kind == y.kind && x.a == y.a && x.b == y.b && x.holdMs == y.holdMs && x.rid == y.rid && x.sid == y.sid &&
         x.rule == y.rule && x.label == y.label;
}

bool AgentDetailActivity::stillPressed(const Button& now) const { return sameButton(now, pressed); }

void AgentDetailActivity::dropHold() {
  if (!hold.active()) return;
  LOG_INF("ALINK", "focus: hold dropped (rid %u sid %u changed under it)", static_cast<unsigned>(rid),
          static_cast<unsigned>(sid));
  hold.cancel();
  pressed = Button{};
}

int AgentDetailActivity::buttonAt(const int x, const int y) const {
  // Mid-hold (a held sample): the board the press began on, never the settle its armed mark restarted.
  if (view.lost || !agentlink::touchCounts(hold.active(), pressBoard, boardNow, boardShown, guard.live(millis()))) {
    return -1;
  }
  for (int i = 0; i < buttonCount; ++i) {
    if (geo.acts[i].contains(x, y)) return buttons[i].off ? -1 : i;
  }
  return -1;
}

// Returns true while a touch owns the screen (a finger is down on a button, or it just acted).
bool AgentDetailActivity::handleTouch() {
  if (!mappedInput.hasTouch() || hold.byConfirm()) return false;
  if (!hold.active()) {
    // A sideways swipe turns the page. Up or down from the head changes the agent; from a
    // request's text it opens Review, to read more (audit P1-12), and elsewhere it does nothing.
    int sx = 0, sy = 0;
    const auto swipe = mappedInput.wasSwipe(&sx, &sy);
    if (sheetOpen && swipe != MappedInputManager::SwipeDir::None) {
      // The sheet open: a swipe down closes it and does nothing else; any other does nothing.
      if (swipe == MappedInputManager::SwipeDir::Down) {
        closeSheet();
        refresh();
        repaint();
      }
      return true;
    }
    if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) {
      // In a form a sideways swipe moves between its questions and the summary, never off the request.
      if (leaf == FocusLeaf::Request && rid && view.qCount > 1) {
        if (swipe == MappedInputManager::SwipeDir::Right) {
          prevQuestion();
        } else {
          advanceAt = 0;
          nextQuestion(false);
        }
        return true;
      }
      turnLeaf(swipe == MappedInputManager::SwipeDir::Left ? 1 : -1);
      return true;
    }
    if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
      if (view.lost) return true;
      if (geo.head.head.contains(sx, sy)) {
        switchAgent(swipe == MappedInputManager::SwipeDir::Up ? 1 : -1);
      } else if (leaf == FocusLeaf::Request && geo.content.contains(sx, sy)) {
        openReview();
      }
      return true;
    }
    int tx = 0, ty = 0;
    if (!touchLive()) {
      // The panel does not show what this touch would act on yet: act on nothing, and when the
      // layout moved since the last paint, show it.
      const bool touched = mappedInput.wasScreenTouchPressed(tx, ty);
      if (mappedInput.wasScreenTapped(tx, ty) || touched) {
        if (boardNow != boardShown && !foldUntil && !graphWaitUntil && !openWaitUntil) repaint();
        return true;
      }
    }
    if (mappedInput.wasScreenTapped(tx, ty)) {
      int index = -1;
      switch (agentui::hitFocus(geo, view, tx, ty, &index)) {
        case FocusHit::Dots:
          turnLeaf(1);
          return true;
        case FocusHit::Close:
          // A tap off the sheet closes it and does nothing else.
          closeSheet();
          refresh();
          repaint();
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
        case FocusHit::Leaf:
          if (leaf == FocusLeaf::Trail) {
            // A call: its kind, how it went and the PC (its detail is there) in the footer; again: off.
            int8_t hit = -1;
            for (int i = 0; i < view.nodeCount; ++i) {
              if (agentui::trailCell(geo, i).contains(tx, ty)) hit = static_cast<int8_t>(i);
            }
            trailSel = hit == trailSel ? -1 : hit;
          }
          touchedLeaf();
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
      pressBoard = boardNow;     // its held samples need this board laid out, nothing more
      selected = hold.target();  // no repaint yet: a tap repaints once, when it acts
      feedback = nullptr;        // a new press ends a refusal's showing
      refusedUntil = 0;
      pressed = selected < buttonCount ? buttons[selected] : Button{};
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
      if (button && !stillPressed(*button)) button = nullptr;  // the board moved under the finger
      if (!button || !hold.onTarget()) {
        LOG_INF("ALINK", "focus: press sent nothing (%s, held %u ms, rid %u)",
                button ? "off its button" : "the board moved", static_cast<unsigned>(hold.heldMs()),
                static_cast<unsigned>(rid));
      }
      const Button was = button ? *button : Button{};
      if (button && hold.onTarget() && activate(*button, hold.heldMs())) return true;
      feedbackAct = selected;
      refresh();
      // A pick in a form moves on to the next question.
      if (button && hold.onTarget() && advanceAfterPick(was)) return true;
      repaintAfterActivate();
      return true;
    }
  }
  return true;
}

void AgentDetailActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  const uint32_t seq = guard.drawing();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  agentui::drawFocus(canvas, geo, view);
  // Black tabs at the side keys while they turn leaves, unless they would cover an answer (the user
  // test saw them over the first option).
  bool sideClear = geo.pageCount > 1 && !view.lost && !view.handed && !view.sheet;
  const agentscreens::Box area = agentscreens::screenArea(renderer);
  const agentui::Box left{area.x, area.y + area.h * 380 / 800, 10, 64};
  const agentui::Box right{area.x + area.w - 10, left.y, 10, 64};
  for (int i = 0; sideClear && i < view.actCount && i < agentui::FOCUS_ACTS; ++i) {
    sideClear = !geo.acts[i].overlaps(left) && !geo.acts[i].overlaps(right);
  }
  if (sideClear) agentscreens::drawSideTabs(renderer, geo.page > 0, geo.page + 1 < geo.pageCount);
  agentscreens::present(renderer, "focus", started, !presented);
  presented = true;
  guard.shown(seq, millis());
}
#endif
