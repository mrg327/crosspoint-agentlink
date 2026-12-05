#if defined(CROSSPOINT_AGENTLINK)
#include "AgentsActivity.h"

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "AgentDetailActivity.h"
#include "AgentGlyphs.h"
#include "agentlink/AgentLinkService.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
using agentlink::Session;

namespace {
// Repaints at most this often while the model changes: e-ink cannot follow bursts of deltas.
constexpr unsigned long MIN_REPAINT_MS = 1000;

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
    refreshRows();
  }
  UiListActivity::onEnter();
}

bool AgentsActivity::preventAutoSleep() { return agentlinksvc::link() != nullptr; }

void AgentsActivity::refreshRows() {
  const agentlink::Link* link = agentlinksvc::link();
  lastRefreshMs = millis();
  if (!link) {
    shownVersion = 0;
    rowCount = 0;
    snprintf(status, sizeof(status), "%s", tr(STR_AGENTS_NO_USB));
    return;
  }
  shownVersion = link->version();
  if (link->state() == agentlink::LinkState::Linked) {
    // "• host  ! 2": the dot marks the link, the count is the waiting requests.
    const size_t waiting = link->model().waitingCount();
    if (waiting > 0) {
      snprintf(status, sizeof(status), "\xE2\x80\xA2 %s  ! %u", link->hostName(), static_cast<unsigned>(waiting));
    } else {
      snprintf(status, sizeof(status), "\xE2\x80\xA2 %s", link->hostName());
    }
  } else {
    snprintf(status, sizeof(status), "%s", tr(STR_AGENTS_SEARCHING));
  }
  const agentlink::Model& m = link->model();
  uint8_t order[ROWS];
  rowCount = static_cast<int>(m.ordered(order, ROWS));
  for (int i = 0; i < rowCount; ++i) {
    const Session& s = m.session(order[i]);
    const bool waiting = m.attentionForSession(s.sid) != nullptr;
    rowSid[i] = s.sid;
    snprintf(rowLabel[i], sizeof(rowLabel[i]), "%s", s.repo[0] ? s.repo : agentName(s.agent));
    const char* detail = s.q[0] ? s.q : s.sum[0] ? s.sum : s.tool;
    if (s.hostName[0]) {
      snprintf(rowSubtitle[i], sizeof(rowSubtitle[i]), "%s \xC2\xB7 %s @%s", agentName(s.agent), detail, s.hostName);
    } else {
      snprintf(rowSubtitle[i], sizeof(rowSubtitle[i]), "%s \xC2\xB7 %s", agentName(s.agent), detail);
    }
    rowIcons[i] = fui::bitmapFromIcon(glyphFor(s, waiting));
    fui::ListItem& item = rowItems[i];
    item = fui::ListItem{};
    item.label = rowLabel[i];
    item.subtitle = rowSubtitle[i];
    item.icon = rowIcons[i];
    item.bold = waiting;
    item.actionValue = static_cast<int16_t>(i);
  }
  emptyItem = fui::ListItem{};
  emptyItem.label = link->state() == agentlink::LinkState::Linked ? tr(STR_AGENTS_NO_SESSIONS) : status;
  emptyItem.enabled = false;
}

void AgentsActivity::loop() {
  const agentlink::Link* link = agentlinksvc::link();
  const uint32_t version = link ? link->version() : 0;
  if (version != shownVersion && millis() - lastRefreshMs >= MIN_REPAINT_MS) {
    {
      RenderLock lock(*this);
      refreshRows();
    }
    requestUpdate();
  }
  UiListActivity::loop();
}

void AgentsActivity::activateIndex(const int index) {
  if (index < 0 || index >= rowCount) return;
  app.clearTapFlash();
  auto detail = makeUniqueNoThrow<AgentDetailActivity>(renderer, mappedInput, rowSid[index]);
  if (!detail) {
    LOG_ERR("ALINK", "OOM: detail screen (%u bytes)", static_cast<unsigned>(sizeof(AgentDetailActivity)));
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) {
    RenderLock lock(*this);
    refreshRows();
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
