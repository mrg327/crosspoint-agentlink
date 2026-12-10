#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_BLE)
#include "AgentPairActivity.h"

#include <AgentUi/Tokens.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <string>

#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

using agentscreens::Box;

namespace {
// Kit II's sizes (REFINE.md 6.11): the 48 px Bluetooth glyph, the passkey in 48 px digits, the PC's
// name in Label.
constexpr int DIGIT = agentui::GLYPH_L;       // glyph cell
constexpr int ADVANCE = 36;                   // the digits are 12 of 24 units wide: cells overlap their margins
constexpr int GROUP_GAP = agentui::GAP_ZONE;  // "123 456"
constexpr int RUNE = agentui::GLYPH_L;
constexpr int RUNE_GAP = 2 * agentui::GAP_ZONE;
constexpr int NAME_GAP = agentui::GAP_ZONE;

const agentglyph::Glyph* const DIGITS[10] = {
    &agentglyph::digit0_48, &agentglyph::digit1_48, &agentglyph::digit2_48, &agentglyph::digit3_48,
    &agentglyph::digit4_48, &agentglyph::digit5_48, &agentglyph::digit6_48, &agentglyph::digit7_48,
    &agentglyph::digit8_48, &agentglyph::digit9_48,
};
}  // namespace

bool AgentPairActivity::shown = false;

AgentPairActivity::AgentPairActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("AgentPair", renderer, mappedInput) {}

void AgentPairActivity::showIfPairing(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  // Only a pairing still going after SHOW_AFTER_MS: one a central drops at once (no one typing on the
  // PC) never costs a refresh over the book.
  const agentlinksvc::Pairing p = agentlinksvc::pairing();
  if (shown || !p.active || p.ageMs < SHOW_AFTER_MS || activityManager.hasPendingAction()) return;
  auto screen = makeUniqueNoThrow<AgentPairActivity>(renderer, mappedInput);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: pairing screen (%u bytes)", static_cast<unsigned>(sizeof(AgentPairActivity)));
    return;
  }
  shown = true;  // set here, so a second pass before onEnter does not push another
  activityManager.pushActivity(std::move(screen));
}

void AgentPairActivity::onEnter() {
  Activity::onEnter();
  shown = true;
  const agentlinksvc::Pairing p = agentlinksvc::pairing();
  {
    RenderLock lock(*this);
    passkey = p.passkey;
    seq = p.seq;
    snprintf(host, sizeof(host), "%s", p.host);
  }
  requestUpdate();
}

void AgentPairActivity::onExit() {
  shown = false;
  Activity::onExit();
}

void AgentPairActivity::loop() {
  const agentlinksvc::Pairing p = agentlinksvc::pairing();
  if (!p.active) {
    finish();
    return;
  }
  if (agentscreens::wentBack(mappedInput, backBox)) {
    agentlinksvc::cancelPairing();
    finish();
    return;
  }
  if (p.seq != seq) {
    // A new attempt: a new passkey.
    {
      RenderLock lock(*this);
      passkey = p.passkey;
      seq = p.seq;
    }
    requestUpdate();
  }
}

void AgentPairActivity::render(RenderLock&&) {
  renderer.clearScreen();
  backBox = agentscreens::drawHeader(renderer, "", &agentglyph::bt24);
  const Box area = agentscreens::screenArea(renderer);
  const int top = area.y + agentscreens::HEADER_H;
  // The PC's name, whole or cut in the middle, under the digits (only once a PC has linked).
  const int nameH = host[0] ? NAME_GAP + renderer.getLineHeight(UI_12_FONT_ID) : 0;
  const int blockH = RUNE + RUNE_GAP + DIGIT + nameH;
  const int y = top + (area.y + area.h - top - blockH) / 2;
  agentscreens::drawGlyph(renderer, agentglyph::bt48, area.x + (area.w - RUNE) / 2, y);

  char digits[8];
  snprintf(digits, sizeof(digits), "%06u", static_cast<unsigned>(passkey % 1000000u));
  const int width = 5 * ADVANCE + GROUP_GAP + DIGIT;
  const int x0 = area.x + (area.w - width) / 2;
  const int dy = y + RUNE + RUNE_GAP;
  for (int i = 0; i < 6; ++i) {
    const int x = x0 + i * ADVANCE + (i >= 3 ? GROUP_GAP : 0);
    agentscreens::drawGlyph(renderer, *DIGITS[digits[i] - '0'], x, dy);
  }
  if (host[0]) {
    const std::string name = agentscreens::middleCut(renderer, UI_12_FONT_ID, host, area.w - 48, false);
    renderer.drawCenteredText(UI_12_FONT_ID, dy + DIGIT + NAME_GAP, name.c_str());
  }
  agentscreens::present(renderer, "pair", millis());
}
#endif
