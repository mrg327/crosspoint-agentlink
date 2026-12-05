#if defined(CROSSPOINT_AGENTLINK)
#include "AgentDetailActivity.h"

#include <AgentLink/Link.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "AgentScreens.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "components/UITheme.h"
#include "fontIds.h"

using agentlink::Attention;
using agentlink::Link;

namespace {
constexpr int BODY_FONT = UI_12_FONT_ID;
constexpr int ROW_FONT = UI_12_FONT_ID;
constexpr int MAX_LINES = 400;
constexpr int MAX_VISIBLE_ROWS = 6;

const char* stateWord(const uint8_t state) {
  switch (state) {
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      return "\xE2\x80\xA6";  // working: an ellipsis
    case AL_SESS_STATE_INPUT:
      return "!";
    case AL_SESS_STATE_ERROR:
      return "\xC3\x97";  // ×
    case AL_SESS_STATE_DONE:
      return "\xE2\x88\x9A";  // √
    default:
      return "\xE2\x80\xA2";  // •
  }
}
}  // namespace

AgentDetailActivity::AgentDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t sid)
    : Activity("AgentDetail", renderer, mappedInput), sid(sid) {}

bool AgentDetailActivity::preventAutoSleep() { return agentscreens::requestWaiting(); }

void AgentDetailActivity::onEnter() {
  Activity::onEnter();
  if (const Link* link = agentlinksvc::link()) {
    if (const Attention* a = link->model().attentionForSession(sid)) rid = a->rid;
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
  const agentlink::Session* s = nullptr;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) s = &m.session(i);
  }
  const Attention* a = rid ? m.attentionFor(rid) : m.attentionForSession(sid);
  if (a && rid == 0) rid = a->rid;

  // Fetch the whole text once when the request only carries a preview.
  if (a && !detailRequested && a->textLen > strlen(a->text) && a->textLen <= agentlink::DETAIL_MAX &&
      link->privacy() != AL_PRIVACY_META) {
    detailRequested = true;
    link->fetchDetail(a->rid);
  }

  char buf[96];
  snprintf(buf, sizeof(buf), "%s %s", s ? stateWord(s->state) : "", s && s->repo[0] ? s->repo : "");
  subtitle = buf;
  if (feedback) {
    subtitle += "  ";
    subtitle += feedback;
    if (feedbackMsg[0]) {
      subtitle += ": ";
      subtitle += feedbackMsg;
    }
  }

  rowCount = 0;
  const auto addRow = [this](const RowKind kind, const char* label, const uint16_t hold, const uint8_t ra = 0,
                             const uint8_t rb = 0) {
    if (rowCount >= static_cast<int>(MAX_ROWS)) return;
    Row& r = rows[rowCount++];
    r = Row{kind};
    r.a = ra;
    r.b = rb;
    r.holdMs = hold;
    snprintf(r.label, sizeof(r.label), "%s", label);
  };

  if (a) {
    title = a->title[0] ? a->title : tr(STR_AGENTS);
    const agentlink::Detail& d = link->detail();
    if (a->questionCount > 0) {
      body.clear();
      for (uint8_t q = 0; q < a->questionCount; ++q) {
        if (!body.empty()) body += "\n";
        body += a->questions[q].header;
        body += ": ";
        body += a->questions[q].text;
      }
      for (uint8_t q = 0; q < a->questionCount; ++q) {
        const agentlink::Question& qu = a->questions[q];
        for (uint8_t o = 0; o < qu.optCount; ++o) {
          char label[72];
          snprintf(label, sizeof(label), "%s %s: %s", (picks[q] & (1u << o)) ? "[x]" : "[ ]", qu.header, qu.opts[o]);
          addRow(RowKind::Toggle, label, 0, q, o);
        }
      }
      bool complete = true;
      for (uint8_t q = 0; q < a->questionCount; ++q) complete &= picks[q] != 0;
      if (complete) addRow(RowKind::Send, tr(STR_AGENTS_SEND), agentlink::APPROVE_HOLD_MS);
    } else {
      body = d.rid == a->rid && d.done && !d.failed ? d.text : a->text;
      if (d.rid == a->rid && !d.done && !d.failed) body += " \xE2\x80\xA6";
      if (a->hasRule) {
        body += "\n\n";
        body += a->rule;
      }
      const bool options = a->offers(AL_ACTION_REPLY) && a->optCount > 0;
      if (options) {
        for (uint8_t i = 0; i < a->optCount; ++i) {
          const bool grant = (a->grantMask & (1u << i)) != 0;
          addRow(RowKind::Option, a->opts[i], grant ? agentlink::GRANT_HOLD_MS : 0, i);
        }
      } else if (a->offers(AL_ACTION_APPROVE)) {
        addRow(RowKind::Approve, tr(STR_AGENTS_APPROVE), agentlink::APPROVE_HOLD_MS);
      }
      if (a->offers(AL_ACTION_APPROVE) && a->hasRule) {
        addRow(RowKind::Always, tr(STR_AGENTS_ALWAYS), agentlink::GRANT_HOLD_MS);
      }
      if (!options && a->offers(AL_ACTION_DENY)) addRow(RowKind::Deny, tr(STR_AGENTS_DENY), 0);
    }
    if (a->offers(AL_ACTION_ACK)) addRow(RowKind::Dismiss, tr(STR_AGENTS_DISMISS), 0);
    if (a->offers(AL_ACTION_FOCUS)) addRow(RowKind::Focus, tr(STR_AGENTS_OPEN_ON_PC), 0);
  } else {
    title = s && s->repo[0] ? s->repo : tr(STR_AGENTS);
    body.clear();
    if (s) {
      if (s->sum[0]) body += s->sum;
      if (s->q[0]) {
        if (!body.empty()) body += "\n\n";
        body += s->q;
      }
    }
    addRow(RowKind::Focus, tr(STR_AGENTS_OPEN_ON_PC), 0);
  }
  if (selected >= rowCount) selected = rowCount > 0 ? rowCount - 1 : 0;
  layoutWidth = 0;  // re-wrap
}

void AgentDetailActivity::layout() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = UITheme::getInstance().getHeaderRect(renderer, true, false);
  const int width = safe.width - 2 * metrics.contentSidePadding;
  const int lineH = renderer.getLineHeight(BODY_FONT);
  const int rowH = renderer.getLineHeight(ROW_FONT) + 12;
  const int shownRows = std::min(rowCount, MAX_VISIBLE_ROWS);
  const int bodyTop = header.y + header.height + metrics.verticalSpacing;
  const int bodyBottom = safe.y + safe.height - shownRows * rowH - 2 * metrics.verticalSpacing - lineH;
  linesPerPage = std::max(1, (bodyBottom - bodyTop) / lineH);
  if (width == layoutWidth) return;
  layoutWidth = width;
  lines.clear();
  size_t start = 0;
  while (start <= body.size() && static_cast<int>(lines.size()) < MAX_LINES) {
    size_t end = body.find('\n', start);
    if (end == std::string::npos) end = body.size();
    const std::string para = body.substr(start, end - start);
    if (para.empty()) {
      lines.emplace_back();
    } else {
      for (auto& l : renderer.wrappedText(BODY_FONT, para.c_str(), width, MAX_LINES)) lines.push_back(std::move(l));
    }
    start = end + 1;
  }
  const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
  page = std::min(page, pages - 1);
}

void AgentDetailActivity::hashScreen() {
  // Urgent: the request (its title, text and answers) and the reply to a command.
  agentlink::Fnv urgent;
  urgent.add(rid);
  urgent.add(feedback);
  urgent.add(feedbackMsg);
  for (int i = 0; i < rowCount; ++i) {
    urgent.add(rows[i].label);
    urgent.add(rows[i].holdMs);
  }
  if (rid) {
    urgent.add(title.c_str());
    urgent.add(body.c_str());
  }
  agentlink::Fnv all;
  all.add(urgent.value());
  all.add(title.c_str());
  all.add(subtitle.c_str());
  all.add(body.c_str());
  all.add(static_cast<uint32_t>(selected));
  all.add(static_cast<uint32_t>(page));
  all.byte(armed ? 1 : 0);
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

const AgentDetailActivity::Row* AgentDetailActivity::selectedRow() const {
  return selected >= 0 && selected < rowCount ? &rows[selected] : nullptr;
}

void AgentDetailActivity::activate(const Row& row, const uint32_t heldMs) {
  Link* link = agentlinksvc::link();
  if (!link) return;
  if (row.holdMs && heldMs < row.holdMs) return;  // let go too early: nothing is sent
  uint32_t id = 0;
  switch (row.kind) {
    case RowKind::Approve:
      id = link->approve(rid, heldMs);
      break;
    case RowKind::Always:
      id = link->approveRule(rid, heldMs);
      break;
    case RowKind::Deny:
      id = link->deny(rid);
      break;
    case RowKind::Option:
      id = link->reply(rid, row.a, row.holdMs ? heldMs : 0);
      break;
    case RowKind::Toggle: {
      const Attention* a = link->model().attentionFor(rid);
      if (!a || row.a >= a->questionCount) return;
      const uint8_t bit = static_cast<uint8_t>(1u << row.b);
      picks[row.a] = a->questions[row.a].multi ? static_cast<uint8_t>(picks[row.a] ^ bit) : bit;
      RenderLock lock(*this);
      rebuild();
      layout();
      return;
    }
    case RowKind::Send: {
      const Attention* a = link->model().attentionFor(rid);
      if (!a) return;
      id = link->answer(rid, picks, a->questionCount, heldMs);
      break;
    }
    case RowKind::Dismiss:
      id = link->ack(sid);
      break;
    case RowKind::Focus:
      id = link->focus(sid, rid);
      break;
  }
  pendingCmd = id;
  LOG_INF("ALINK", "cmd %u sent: row %d sid %u rid %u", static_cast<unsigned>(id), static_cast<int>(row.kind),
          static_cast<unsigned>(sid), static_cast<unsigned>(rid));
  feedback = id ? tr(STR_AGENTS_SENT) : tr(STR_AGENTS_REFUSED);
  feedbackMsg[0] = '\0';
  RenderLock lock(*this);
  rebuild();
}

void AgentDetailActivity::loop() {
  Link* link = agentlinksvc::link();
  if (!link) {
    finish();  // USB gone
    return;
  }
  // The request was answered here or on the PC, or it expired: back to the list.
  if (rid && !link->model().attentionFor(rid)) {
    finish();
    return;
  }
  const agentlink::CmdOutcome& out = link->lastOutcome();
  if (pendingCmd && out.id == pendingCmd) {
    pendingCmd = 0;
    LOG_INF("ALINK", "cmd %u %s: %s", static_cast<unsigned>(out.id), out.ok ? "ok" : "refused", out.msg);
    // Done or refused: either way the user sees how the command ended (one repaint).
    feedback = out.ok ? tr(STR_AGENTS_DONE) : tr(STR_AGENTS_REFUSED);
    if (out.ok) {
      feedbackMsg[0] = '\0';
    } else {
      snprintf(feedbackMsg, sizeof(feedbackMsg), "%s", out.msg);
    }
    scannedVersion = 0;  // rebuild below
    if (foldUntil) {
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
  if (gate.due(wantUrgent, wantAll, millis())) repaint();

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  if (handleTouch()) return;

  const Row* row = selectedRow();
  if (mappedInput.wasPressed(MappedInputManager::Button::Confirm)) {
    holding = true;
    armed = false;
    holdStart = millis();
  }
  if (holding && row && row->holdMs && !armed && mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      millis() - holdStart >= row->holdMs) {
    armed = true;  // one repaint: the hold mark fills, "Release" shows
    repaint();
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    const uint32_t held = static_cast<uint32_t>(millis() - holdStart);
    const bool wasHolding = holding;
    holding = false;
    armed = false;
    if (wasHolding && row) activate(*row, held);
    repaintAfterActivate();
    return;
  }
  if (holding) return;  // no navigation mid-hold

  const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) && page + 1 < pages) {
    ++page;
    repaint();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up) && page > 0) {
    --page;
    repaint();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right) && rowCount > 0) {
    selected = (selected + 1) % rowCount;
    repaint();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Left) && rowCount > 0) {
    selected = (selected + rowCount - 1) % rowCount;
    repaint();
  }
}

int AgentDetailActivity::rowAt(const int x, const int y) const {
  if (rowHPx <= 0 || x < rowLeftPx || x >= rowLeftPx + rowWidthPx || y < rowsTopPx) return -1;
  const int i = (y - rowsTopPx) / rowHPx;
  if (i >= shownRowsN) return -1;
  const int idx = firstRowShown + i;
  return idx < rowCount ? idx : -1;
}

// Returns true while a touch owns the screen (a finger is down on a row, or it just acted).
bool AgentDetailActivity::handleTouch() {
  if (!mappedInput.hasTouch() || holding) return false;
  int tx = 0, ty = 0;
  if (!touchHolding && mappedInput.wasScreenTouchPressed(tx, ty)) {
    const int idx = rowAt(tx, ty);
    if (idx < 0) return false;
    selected = idx;  // no repaint yet: a tap repaints once, when it acts
    touchHolding = true;
    touchOnRow = true;
    armed = false;
    holdStart = millis();
  }
  if (!touchHolding) return false;
  if (mappedInput.isScreenTouchHeld(tx, ty)) touchOnRow = rowAt(tx, ty) == selected;
  const Row* row = selectedRow();
  if (row && row->holdMs && !armed && touchOnRow && millis() - holdStart >= row->holdMs) {
    armed = true;  // one repaint: the hold mark fills, "Release" shows
    repaint();
  }
  if (mappedInput.wasScreenTouchReleased()) {
    const uint32_t held = static_cast<uint32_t>(millis() - holdStart);
    touchHolding = false;
    armed = false;
    // A finger that slid off the row (or swiped) sends nothing.
    if (row && touchOnRow) activate(*row, held);
    repaintAfterActivate();
  }
  return true;
}

void AgentDetailActivity::render(RenderLock&&) {
  layout();  // orientation may have changed
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = UITheme::getInstance().getHeaderRect(renderer, true, false);
  const int left = safe.x + metrics.contentSidePadding;
  const int width = safe.width - 2 * metrics.contentSidePadding;
  const int lineH = renderer.getLineHeight(BODY_FONT);
  const int rowH = renderer.getLineHeight(ROW_FONT) + 12;

  renderer.clearScreen();
  GUI.drawHeader(renderer, header, title.c_str(), subtitle.c_str());

  int y = header.y + header.height + metrics.verticalSpacing;
  const int first = page * linesPerPage;
  for (int i = first; i < first + linesPerPage && i < static_cast<int>(lines.size()); ++i) {
    renderer.drawText(BODY_FONT, left, y, lines[i].c_str());
    y += lineH;
  }
  const int pages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
  const int shownRows = std::min(rowCount, MAX_VISIBLE_ROWS);
  const int rowsTop = safe.y + safe.height - shownRows * rowH - metrics.verticalSpacing;
  if (pages > 1) {
    char pageText[16];
    snprintf(pageText, sizeof(pageText), "%d/%d", page + 1, pages);
    const int w = renderer.getTextWidth(SMALL_FONT_ID, pageText);
    renderer.drawText(SMALL_FONT_ID, left + width - w, rowsTop - metrics.verticalSpacing - lineH, pageText);
  }

  // A window of rows that keeps the selection in view.
  const int firstRow = std::clamp(selected - shownRows + 1, 0, std::max(0, rowCount - shownRows));
  rowsTopPx = rowsTop;
  rowHPx = rowH;
  rowLeftPx = left;
  rowWidthPx = width;
  firstRowShown = firstRow;
  shownRowsN = shownRows;
  for (int i = 0; i < shownRows; ++i) {
    const int idx = firstRow + i;
    const Row& r = rows[idx];
    const int ry = rowsTop + i * rowH;
    const bool sel = idx == selected;
    if (sel) {
      renderer.fillRect(left, ry, width, rowH - 4, true);
    } else {
      renderer.drawRect(left, ry, width, rowH - 4, true);
    }
    int labelRight = left + width - 12;
    if (r.holdMs) {
      // Hold mark: an empty bar, filled once the hold is long enough. Longer bar = longer hold.
      const int barW = r.holdMs >= agentlink::GRANT_HOLD_MS ? 36 : 24;
      const int barH = 10;
      const int bx = left + width - 12 - barW;
      const int by = ry + (rowH - 4 - barH) / 2;
      const bool filled = sel && armed;
      renderer.drawRect(bx, by, barW, barH, !sel);
      if (filled) renderer.fillRect(bx, by, barW, barH, !sel);
      labelRight = bx - 8;
    }
    const std::string label = renderer.truncatedText(ROW_FONT, r.label, labelRight - left - 12);
    renderer.drawText(ROW_FONT, left + 12, ry + 4, label.c_str(), !sel);
  }

  const Row* row = selectedRow();
  const char* confirm = !row               ? ""
                        : armed            ? tr(STR_AGENTS_RELEASE)
                        : row->holdMs != 0 ? tr(STR_AGENTS_HOLD)
                                           : tr(STR_SELECT);
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirm, tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(agentscreens::nextRefresh(paintsUntilHalf));
}
#endif
