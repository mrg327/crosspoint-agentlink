#if defined(CROSSPOINT_AGENTLINK)
#include "AgentsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "AgentDetailActivity.h"
#include "AgentLegendActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

using agentlink::Session;
using agentscreens::Box;

AgentsActivity::AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Agents", renderer, mappedInput) {}

bool AgentsActivity::preventAutoSleep() { return agentscreens::requestWaiting(); }

void AgentsActivity::onEnter() {
  Activity::onEnter();
  show();
}

void AgentsActivity::scan(const bool store) {
  const agentlink::Link* link = agentlinksvc::link();
  scannedVersion = link ? link->version() : 0;
  const bool isLive = link && link->state() == agentlink::LinkState::Linked;
  scannedLive = isLive;
  agentlink::Fnv urgent;
  agentlink::Fnv all;
  urgent.byte(isLive ? 1 : 0);
  if (!isLive) {
    // The last tiles stay, hatched: nothing to read from the link.
    for (int i = 0; i < tileCount; ++i) urgent.add(tiles[i].sid);
    all.add(urgent.value());
    all.add(static_cast<uint32_t>(page));
    wantUrgent = urgent.value();
    wantAll = all.value();
    if (store) live = false;
    return;
  }
  const agentlink::Model& m = link->model();
  const uint32_t now = link->unixNow();
  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = m.ordered(order, agentlink::MAX_SESSIONS);
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    const Session& s = m.session(order[i]);
    if (s.state == AL_SESS_STATE_ENDED) continue;
    Tile t;
    t.sid = s.sid;
    t.waiting = m.attentionForSession(s.sid) != nullptr;
    t.glyph = &agentscreens::stateGlyph(s, t.waiting, false);
    snprintf(t.name, sizeof(t.name), "%s", s.repo[0] ? s.repo : "?");
    agentscreens::formatAge(t.age, sizeof(t.age), now, s.tst);
    // Urgent: which sessions there are and which wait for the user.
    urgent.add(t.sid);
    urgent.byte(t.waiting ? 1 : 0);
    all.add(t.name);
    all.add(t.age);
    const uintptr_t glyphId = reinterpret_cast<uintptr_t>(t.glyph);
    all.add(&glyphId, sizeof(glyphId));
    if (store) tiles[count] = t;
    ++count;
  }
  all.add(urgent.value());
  all.add(static_cast<uint32_t>(page));
  wantUrgent = urgent.value();
  wantAll = all.value();
  if (!store) return;
  live = true;
  tileCount = count;
  page = std::min(page, pages() - 1);
}

void AgentsActivity::show() {
  {
    RenderLock lock(*this);
    scan(true);
  }
  LOG_INF("ALINK", "tiles repaint: urgent %08x all %08x", static_cast<unsigned>(wantUrgent),
          static_cast<unsigned>(wantAll));
  gate.show(wantUrgent, wantAll, millis());
  requestUpdate();
}

Box AgentsActivity::tileBox(const int slot) const {
  const Box area = agentscreens::screenArea(renderer);
  const int top = area.y + agentscreens::HEADER_H + PAD;
  // One or two sessions: full-width tiles, taller, so names fit whole; more: two across.
  if (tileCount <= 2) {
    const int h = tileCount == 1 ? WIDE_H1 : WIDE_H2;
    return Box{area.x + PAD, top + slot * (h + GAP), area.w - 2 * PAD, h};
  }
  const int w = (area.w - 2 * PAD - GAP) / 2;
  return Box{area.x + PAD + (slot % 2) * (w + GAP), top + (slot / 2) * (TILE_H + GAP), w, TILE_H};
}

void AgentsActivity::loop() {
  const agentlink::Link* link = agentlinksvc::link();
  const bool isLive = link && link->state() == agentlink::LinkState::Linked;
  if ((link ? link->version() : 0) != scannedVersion || isLive != scannedLive) {
    scan(false);
    LOG_INF("ALINK", "tiles v%u: urgent %08x all %08x", static_cast<unsigned>(scannedVersion),
            static_cast<unsigned>(wantUrgent), static_cast<unsigned>(wantAll));
  }
  if (gate.due(wantUrgent, wantAll, millis())) show();
  // Waiting for the PC (never linked, or lost): a PC that lost its bond may pair again while this
  // shows, and 2 min after.
  if (!isLive) agentlinksvc::holdPairWindow();

  if (agentscreens::wentBack(mappedInput, backBox)) {
    finish();
    return;
  }

  // The side keys (and the front ones on button boards) page; so does a swipe up or down.
  int step = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    step = 1;
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
             mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    step = -1;
  } else if (mappedInput.hasTouch()) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up) step = 1;
    if (swipe == MappedInputManager::SwipeDir::Down) step = -1;
  }
  if (step != 0) {
    const int next = std::clamp(page + step, 0, pages() - 1);
    if (next != page) {
      page = next;
      show();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) && live && tileCount > 0) {
    open(page * PER_PAGE);
    return;
  }

  int x = 0, y = 0;
  // The PC glyph at the header's right opens the Legend (until the Deck's rail has its own mark).
  if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y) && legendBox.contains(x, y)) {
    openLegend();
    return;
  }
  if (live && mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y)) {
    for (int slot = 0; slot < PER_PAGE; ++slot) {
      const int i = page * PER_PAGE + slot;
      if (i < tileCount && tileBox(slot).contains(x, y)) {
        open(i);
        return;
      }
    }
  }
}

void AgentsActivity::open(const int index) {
  if (index < 0 || index >= tileCount) return;
  auto detail = makeUniqueNoThrow<AgentDetailActivity>(renderer, mappedInput, tiles[index].sid);
  if (!detail) {
    LOG_ERR("ALINK", "OOM: detail screen (%u bytes)", static_cast<unsigned>(sizeof(AgentDetailActivity)));
    return;
  }
  // Back from the session: the tiles repaint anyway, with what is current.
  startActivityForResult(std::move(detail), [this](const ActivityResult&) {
    {
      RenderLock lock(*this);
      scan(true);
    }
    gate.show(wantUrgent, wantAll, millis());
  });
}

void AgentsActivity::openLegend() {
  auto legend = makeUniqueNoThrow<AgentLegendActivity>(renderer, mappedInput);
  if (!legend) {
    LOG_ERR("ALINK", "OOM: legend screen (%u bytes)", static_cast<unsigned>(sizeof(AgentLegendActivity)));
    return;
  }
  startActivityForResult(std::move(legend), [this](const ActivityResult&) {
    {
      RenderLock lock(*this);
      scan(true);
    }
    gate.show(wantUrgent, wantAll, millis());
  });
}

void AgentsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  backBox =
      agentscreens::drawHeader(renderer, tr(STR_AGENTS), live ? &agentglyph::monitor28 : &agentglyph::monitor_off28);
  const Box area = agentscreens::screenArea(renderer);
  // The PC glyph's touch box (drawHeader puts the 28 px glyph 16 px from the right edge).
  legendBox = Box{area.x + area.w - 16 - 28 - 14, area.y, 56, agentscreens::HEADER_H};

  if (tileCount == 0) {
    // No sessions: a PC with a check. No link yet: the PC crossed out, and one line.
    const int top = area.y + agentscreens::HEADER_H;
    const int lineH = renderer.getLineHeight(UI_12_FONT_ID);
    const int gy = top + (area.y + area.h - top - 120 - (live ? 0 : 16 + lineH)) / 2;
    agentscreens::drawGlyph(renderer, live ? agentglyph::monitor_ok120 : agentglyph::monitor_off_thin120,
                            area.x + (area.w - 120) / 2, gy);
    if (!live) renderer.drawCenteredText(UI_12_FONT_ID, gy + 120 + 16, tr(STR_AGENTS_SEARCHING));
    renderer.displayBuffer(agentscreens::nextRefresh(paintsUntilHalf));
    return;
  }

  const int nameH = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
  const int ageH = renderer.getLineHeight(UI_10_FONT_ID);
  for (int slot = 0; slot < PER_PAGE; ++slot) {
    const int i = page * PER_PAGE + slot;
    if (i >= tileCount) break;
    const Tile& t = tiles[i];
    const Box b = tileBox(slot);
    const bool black = t.waiting && live;  // the needs-you tile
    if (black) {
      renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 12, Color::Black);
    } else {
      renderer.drawRoundedRect(b.x, b.y, b.w, b.h, 2, 12, true);
      if (!live) agentscreens::drawHatch(renderer, Box{b.x + 4, b.y + 4, b.w - 8, b.h - 8});
    }
    const int gy = b.y + (b.h - (52 + 10 + nameH + 4 + ageH)) / 2;
    const int gx = b.x + (b.w - 52) / 2;
    // A long name steps down to the smaller UI font before it is cut in the middle.
    const int nameFont = renderer.getTextWidth(NOTOSANS_16_FONT_ID, t.name, EpdFontFamily::BOLD) <= b.w - 24
                             ? NOTOSANS_16_FONT_ID
                             : UI_12_FONT_ID;
    const std::string name = agentscreens::middleCut(renderer, nameFont, t.name, b.w - 24, true);
    const int nameW = renderer.getTextWidth(nameFont, name.c_str(), EpdFontFamily::BOLD);
    const int ageW = renderer.getTextWidth(UI_10_FONT_ID, t.age);
    const int ny = gy + 52 + 10;
    const int ay = ny + nameH + 4;
    if (!live) {
      // Clear patches so the glyph and the text read over the hatch.
      renderer.fillRect(gx - 4, gy - 4, 60, 60, false);
      renderer.fillRect(b.x + (b.w - nameW) / 2 - 6, ny, nameW + 12, nameH, false);
      if (t.age[0]) renderer.fillRect(b.x + (b.w - ageW) / 2 - 6, ay, ageW + 12, ageH, false);
    }
    // On the black tile the white disc keeps its "!" knocked out in black.
    agentscreens::drawGlyph(renderer, *t.glyph, gx, gy, !black);
    // Same baseline in every tile, whichever font the name needed.
    const int nameDy = renderer.getFontAscenderSize(NOTOSANS_16_FONT_ID) - renderer.getFontAscenderSize(nameFont);
    renderer.drawText(nameFont, b.x + (b.w - nameW) / 2, ny + nameDy, name.c_str(), !black, EpdFontFamily::BOLD);
    if (t.age[0]) renderer.drawText(UI_10_FONT_ID, b.x + (b.w - ageW) / 2, ay, t.age, !black);
  }

  if (pages() > 1) {
    char pageText[12];
    snprintf(pageText, sizeof(pageText), "%d / %d", page + 1, pages());
    renderer.drawCenteredText(UI_10_FONT_ID, area.y + area.h - ageH - 16, pageText);
    agentscreens::drawSideTabs(renderer);
  }
  renderer.displayBuffer(agentscreens::nextRefresh(paintsUntilHalf));
}
#endif
