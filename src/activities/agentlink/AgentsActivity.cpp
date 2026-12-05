#if defined(CROSSPOINT_AGENTLINK)
#include "AgentsActivity.h"

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>
#include <utility>

#include "AgentDetailActivity.h"
#include "AgentGlyphs.h"
#include "AgentScreens.h"
#include "agentlink/AgentLinkService.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
using agentlink::Session;

namespace {
const freeink::Icon& glyphFor(const Session& s, const bool waiting) {
  if (waiting) return agent_glyph_wait;
  switch (s.state) {
    case AL_SESS_STATE_INPUT:
      return agent_glyph_wait;
    case AL_SESS_STATE_ERROR:
      return agent_glyph_error;
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      return agent_glyph_work;
    case AL_SESS_STATE_DONE:
      return agent_glyph_done;
    case AL_SESS_STATE_ENDED:
      return agent_glyph_ended;
    default:
      return agent_glyph_idle;
  }
}

const char* agentName(const uint8_t agent) {
  switch (agent) {
    case AL_AGENT_CLAUDE:
      return "Claude";
    case AL_AGENT_COPILOT:
      return "Copilot";
    case AL_AGENT_CLOUD:
      return "Cloud";
    case AL_AGENT_SHELL:
      return "$";
    case AL_AGENT_PI:
      return "pi";
    default:
      return "?";
  }
}
}  // namespace

AgentsActivity::AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Agents", renderer, mappedInput) {}

void AgentsActivity::onEnter() {
  {
    RenderLock lock;
    scan(true);
  }
  gate.show(wantUrgent, wantAll, millis());
  UiListActivity::onEnter();
}

bool AgentsActivity::preventAutoSleep() { return agentscreens::requestWaiting(); }

void AgentsActivity::scan(const bool store) {
  const agentlink::Link* link = agentlinksvc::link();
  scannedVersion = link ? link->version() : 0;
  agentlink::Fnv urgent;
  agentlink::Fnv all;
  char statusBuf[sizeof(status)];
  if (!link) {
    snprintf(statusBuf, sizeof(statusBuf), "%s", tr(STR_AGENTS_NO_USB));
  } else if (link->state() == agentlink::LinkState::Linked) {
    // "• host  ! 2": the dot marks the link, the count is the waiting requests.
    const size_t waiting = link->model().waitingCount();
    if (waiting > 0) {
      snprintf(statusBuf, sizeof(statusBuf), "\xE2\x80\xA2 %s  ! %u", link->hostName(), static_cast<unsigned>(waiting));
    } else {
      snprintf(statusBuf, sizeof(statusBuf), "\xE2\x80\xA2 %s", link->hostName());
    }
  } else {
    snprintf(statusBuf, sizeof(statusBuf), "%s", tr(STR_AGENTS_SEARCHING));
  }
  // Urgent: the link state (in the status), which requests wait, and (below) which rows show "!".
  urgent.add(statusBuf);
  if (link) {
    const agentlink::Model& m = link->model();
    for (size_t i = 0; i < m.attentionCount(); ++i) urgent.add(m.attention(i).rid);
  }

  const bool linked = link && link->state() == agentlink::LinkState::Linked;
  const char* emptyLabel = linked ? tr(STR_AGENTS_NO_SESSIONS) : nullptr;  // nullptr: the status
  if (store) {
    memcpy(status, statusBuf, sizeof(status));
    rowCount = 0;
  }
  if (link) {
    const agentlink::Model& m = link->model();
    uint8_t order[ROWS];
    const size_t n = m.ordered(order, ROWS);
    for (size_t i = 0; i < n; ++i) {
      const Session& s = m.session(order[i]);
      const bool waiting = m.attentionForSession(s.sid) != nullptr;
      char labelBuf[sizeof(rowLabel[0])];
      char subtitleBuf[sizeof(rowSubtitle[0])];
      char* label = store ? rowLabel[i] : labelBuf;
      char* subtitle = store ? rowSubtitle[i] : subtitleBuf;
      snprintf(label, sizeof(labelBuf), "%s", s.repo[0] ? s.repo : agentName(s.agent));
      // The question or summary only: the state glyph shows activity, a tool name would change on
      // every call.
      const char* detail = s.q[0] ? s.q : s.sum;
      snprintf(subtitle, sizeof(subtitleBuf), "%s%s%s%s%s", agentName(s.agent), detail[0] ? " \xC2\xB7 " : "", detail,
               s.hostName[0] ? " @" : "", s.hostName);
      const freeink::Icon& glyph = glyphFor(s, waiting);
      // A "!" row asks for the user, so it appearing or going (state change, session gone) is
      // urgent like a request: a stale "!" would read as something still waiting.
      if (&glyph == &agent_glyph_wait) urgent.add(s.sid);
      all.add(label);
      all.add(subtitle);
      const uintptr_t glyphId = reinterpret_cast<uintptr_t>(&glyph);
      all.add(&glyphId, sizeof(glyphId));
      all.byte(waiting ? 1 : 0);  // bold
      if (!store) continue;
      rowSid[i] = s.sid;
      rowIcons[i] = fui::bitmapFromIcon(glyph);
      fui::ListItem& item = rowItems[i];
      item = fui::ListItem{};
      item.label = rowLabel[i];
      item.subtitle = rowSubtitle[i];
      item.icon = rowIcons[i];
      item.bold = waiting;
      item.actionValue = static_cast<int16_t>(i);
      rowCount = static_cast<int>(i + 1);
    }
  }
  all.add(emptyLabel ? emptyLabel : statusBuf);
  all.add(urgent.value());
  wantUrgent = urgent.value();
  wantAll = all.value();
  if (!store) return;
  emptyItem = fui::ListItem{};
  emptyItem.label = emptyLabel ? emptyLabel : status;
  emptyItem.enabled = false;
}

void AgentsActivity::show() {
  {
    RenderLock lock(*this);
    scan(true);
  }
  LOG_INF("ALINK", "list repaint: urgent %08x all %08x", static_cast<unsigned>(wantUrgent),
          static_cast<unsigned>(wantAll));
  gate.show(wantUrgent, wantAll, millis());
  requestUpdate();
}

void AgentsActivity::loop() {
  const agentlink::Link* link = agentlinksvc::link();
  if ((link ? link->version() : 0) != scannedVersion) {
    scan(false);
    LOG_INF("ALINK", "list v%u: urgent %08x all %08x", static_cast<unsigned>(scannedVersion),
            static_cast<unsigned>(wantUrgent), static_cast<unsigned>(wantAll));
  }
  if (gate.due(wantUrgent, wantAll, millis())) show();
  UiListActivity::loop();
}

void AgentsActivity::render(RenderLock&& lock) {
  if (agentscreens::nextRefresh(paintsUntilHalf) == HalDisplay::HALF_REFRESH) {
    renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);
  }
  UiListActivity::render(std::move(lock));
}

void AgentsActivity::activateIndex(const int index) {
  if (index < 0 || index >= rowCount) return;
  app.clearTapFlash();
  auto detail = makeUniqueNoThrow<AgentDetailActivity>(renderer, mappedInput, rowSid[index]);
  if (!detail) {
    LOG_ERR("ALINK", "OOM: detail screen (%u bytes)", static_cast<unsigned>(sizeof(AgentDetailActivity)));
    return;
  }
  // Back from the session: the list repaints anyway, with what is current.
  startActivityForResult(std::move(detail), [this](const ActivityResult&) {
    {
      RenderLock lock(*this);
      scan(true);
    }
    gate.show(wantUrgent, wantAll, millis());
  });
}

void AgentsActivity::drawChrome() {
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_AGENTS), status);
}

void AgentsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowCount > 0 ? rowItems : &emptyItem;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.iconSize = 24;
  props.labelText = screen.theme().bodyText;
  props.labelText.maxLines = 1;
  props.subtitleText = screen.theme().smallText;
  props.subtitleText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
#endif
