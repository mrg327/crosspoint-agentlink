#if defined(CROSSPOINT_AGENTLINK)
#include "AgentKeysActivity.h"

#include <AgentLink/Stroke.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "AgentDetailActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

using agentlink::Link;
using agentscreens::Box;

namespace {
constexpr int SIDE = 16;
constexpr int BOX_H = 150;
constexpr int BOX_MIN_H = 90;
constexpr int STRIP_H = 56;
constexpr int KEY_W = 44;
constexpr int KEY_H = 62;
constexpr int KEY_MIN_H = 40;
constexpr int KEY_GAP = 3;
constexpr int ROW_GAP = 8;
constexpr int BOTTOM = 16;
// A repaint waits this long after the last tap (and only when what it shows changed).
constexpr unsigned long PAUSE_MS = 500;
// A swipe that starts this close to the left edge is never a word: the edge swipe there is back.
// The SDK's back band is the left 25 % (120 px: q w e a s z), too wide for a keyboard whose words
// start there, so a letter swipe from further in types and only one from here can be back.
constexpr int BACK_EDGE_PX = 24;
// After a tile tap the repaint waits for the daemon's answer (the new line) this long at most.
constexpr unsigned long REPLY_WAIT_MS = 1500;
constexpr int TILE_GAP = 8;
constexpr int TILE_GLYPH = 48;
// The touch rate goes to the log once per boot, from the first swipe at least this long.
constexpr uint32_t RATE_LOG_MIN_MS = 200;
bool rateLogged = false;

const char* const LETTERS[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
// The symbols layer: digits and what PROTOCOL §6a types literally.
const char* const SYMBOLS[3] = {"1234567890", "-_./:~=+@", "#%&*?!'"};

// The daemon's built-in tile ids (core tiles.rs) and their glyphs; any other id is drawn as its word.
struct TileGlyph {
  const char* id;
  const agentglyph::Glyph* glyph;
};
constexpr TileGlyph TILE_GLYPHS[] = {
    {"yes", &agentglyph::yes48},         {"no", &agentglyph::no48},       {"continue", &agentglyph::continue48},
    {"stop", &agentglyph::stop48},       {"tests", &agentglyph::tests48}, {"commit", &agentglyph::commit48},
    {"explain", &agentglyph::explain48}, {"undo", &agentglyph::undo48},
};
const agentglyph::Glyph* tileGlyph(const char* id) {
  for (const TileGlyph& t : TILE_GLYPHS) {
    if (strcmp(t.id, id) == 0) return t.glyph;
  }
  return nullptr;
}

bool isLetter(const uint16_t cp) { return cp >= 'a' && cp <= 'z'; }
bool isSymbol(const uint16_t cp) { return cp > 0x20 && cp < 0x7F && !isLetter(cp); }
}  // namespace

AgentKeysActivity::AgentKeysActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint32_t sid)
    : Activity("AgentKeys", renderer, mappedInput), sid(sid) {}

void AgentKeysActivity::onEnter() {
  Activity::onEnter();
  agentlinksvc::setTyping(true);
  // One kid per opening; a layer switch keeps it.
  kid = (static_cast<uint32_t>(millis()) & 0xFFFFFFu) | 1u;
  if (const Link* link = agentlinksvc::link()) {
    welcomes = link->welcomeCount();
    const agentlink::Model& m = link->model();
    for (size_t i = 0; i < m.sessionCount(); ++i) {
      if (m.session(i).sid == sid) repo = m.session(i).repo;
    }
  }
  if (repo.empty()) repo = tr(STR_AGENTS);
  {
    RenderLock lock(*this);
    buildLayout();
  }
  sendLayout();
  repaint();  // the keyboard, once: a half refresh
}

void AgentKeysActivity::onExit() {
  // Left without Back or Send (sleep, link change): keep what was typed, as Back does.
  if (!closed) {
    if (Link* link = agentlinksvc::link()) link->kbEnd(false);
    closed = true;
  }
  agentlinksvc::setTyping(false);
  Activity::onExit();
}

void AgentKeysActivity::buildLayout() {
  const Box area = agentscreens::screenArea(renderer);
  const int left = area.x + SIDE;
  const int width = area.w - 2 * SIDE;
  const int textTop = area.y + agentscreens::HEADER_H + 18;
  const int fixed = (textTop - area.y) + 12 + STRIP_H + 16 + BOTTOM;
  int keyH = KEY_H;
  int boxH = std::min(BOX_H, area.h - fixed - (4 * keyH + 3 * ROW_GAP));
  if (boxH < BOX_MIN_H) {  // landscape: shorter keys first, then the box
    keyH = std::max(KEY_MIN_H, (area.h - fixed - BOX_MIN_H - 3 * ROW_GAP) / 4);
    boxH = std::max(60, area.h - fixed - (4 * keyH + 3 * ROW_GAP));
  }
  textBox = Box{left, textTop, width, boxH};
  stripBox = Box{left, textTop + boxH + 12, width, STRIP_H};
  // The tiles key needs a daemon that sends tiles (proto 0.28).
  const Link* link = agentlinksvc::link();
  const bool tilesKey = link && link->peerMinor() >= agentlink::KB_REPLIES_MINOR;

  const int keyW = std::min(KEY_W, (area.w - 8 - 9 * KEY_GAP) / 10);
  const int wideW = keyW * 3 / 2;
  const int rowW = 10 * keyW + 9 * KEY_GAP;
  const int top = area.y + area.h - BOTTOM - (4 * keyH + 3 * ROW_GAP);
  const char* const* rows = symbols ? SYMBOLS : LETTERS;
  keyCount = 0;
  const auto add = [this, keyH](const uint16_t cp, const int x, const int y, const int w) {
    if (keyCount >= static_cast<int>(MAX_KEYS)) return;
    keys[keyCount++] = Key{cp, Box{x, y, w, keyH}};
  };
  for (int r = 0; r < 3; ++r) {
    const int n = static_cast<int>(strlen(rows[r]));
    const int y = top + r * (keyH + ROW_GAP);
    const int w = n * keyW + (n - 1) * KEY_GAP + (r == 2 ? 2 * (wideW + KEY_GAP) : 0);
    int x = area.x + (area.w - w) / 2;
    if (r == 2) {
      add(agentlink::KB_CP_LAYER, x, y, wideW);
      x += wideW + KEY_GAP;
    }
    for (int i = 0; i < n; ++i, x += keyW + KEY_GAP) add(static_cast<uint8_t>(rows[r][i]), x, y, keyW);
    if (r == 2) add(agentlink::KB_CP_BACKSPACE, x, y, wideW);
  }
  // [tiles] space (wide) and Send, as wide together as the top row.
  const int y = top + 3 * (keyH + ROW_GAP);
  const int sendW = rowW * 130 / 466;
  int x = area.x + (area.w - rowW) / 2;
  const int end = x + rowW;
  if (tilesKey) {
    add(CP_TILES, x, y, wideW);
    x += wideW + 6;
  }
  add(agentlink::KB_CP_SPACE, x, y, end - sendW - 6 - x);
  add(CP_SEND, end - sendW, y, sendW);
  tilesBox = Box{left, stripBox.y, width, y - ROW_GAP - stripBox.y};
}

bool AgentKeysActivity::sendLayout() {
  Link* link = agentlinksvc::link();
  if (!link) return false;
  agentlink::KeyRect rects[MAX_KEYS];
  size_t n = 0;
  for (int i = 0; i < keyCount; ++i) {
    if (keys[i].cp == CP_SEND || keys[i].cp == CP_TILES) continue;  // not keys the daemon reads
    const Box& b = keys[i].box;
    rects[n++] = agentlink::KeyRect{keys[i].cp, static_cast<int16_t>(b.x), static_cast<int16_t>(b.y),
                                    static_cast<uint16_t>(b.w), static_cast<uint16_t>(b.h)};
  }
  const uint32_t id = link->kbStart(kid, sid, rects, n);
  LOG_INF("ALINK", "keys open: kid %u sid %u, %u keys%s -> %u", static_cast<unsigned>(kid), static_cast<unsigned>(sid),
          static_cast<unsigned>(n), symbols ? " (symbols)" : "", static_cast<unsigned>(id));
  return id != 0;
}

void AgentKeysActivity::apply(const agentlink::KbCands& c) {
  // The key of the tap this answers.
  const uint16_t cp = c.seq >= 1 && c.seq <= seq && seq - c.seq < PENDING ? pendingCp[c.seq % PENDING] : 0;
  const bool swipe = cp == CP_SWIPE;
  if (c.err == AL_RESULT_ERR_UNSUPPORTED) {
    err = Err::Unsupported;  // not a terminal the daemon can type into (Kitty only today)
    return;
  }
  if (c.err != agentlink::KB_ERR_NONE) {
    // Denied: a request is open (or a question waits), nothing was typed. Stale: the daemon lost
    // the keyboard; open it again.
    err = Err::Denied;
    if (c.err == AL_RESULT_ERR_STALE) relayout = true;  // sent by loop() once the render lock is let go
    return;
  }
  err = Err::None;
  const auto takeCands = [this, &c]() {
    candCount = c.count;
    for (uint8_t i = 0; i < agentlink::KB_MAX_CANDS; ++i) cands[i] = i < c.count ? c.cands[i] : "";
    typed = c.typed;
  };
  if (c.hasLine) {
    // Proto 0.27: the daemon's own state; the text is its line (Link::kbLine, taken in loop()).
    takeCands();
    return;
  }
  if (cp == agentlink::KB_CP_SPACE) {
    // Ends the word: the next letter starts a new one. The candidates stay pickable.
    tapOpen = false;
    glue = false;
    takeCands();
    typed = agentlink::KB_ERR_NONE;
    return;
  }
  if (cp == agentlink::KB_CP_BACKSPACE) {
    // The daemon erases the last word.
    if (!words.empty()) words.pop_back();
    tapOpen = false;
    glue = false;
    prefix.clear();
    candCount = 0;
    typed = agentlink::KB_ERR_NONE;
    return;
  }
  if (isSymbol(cp)) {
    // Typed literally, glued to the word before it and the one after it.
    const std::string joined = (words.empty() ? std::string() : words.back()) + static_cast<char>(cp);
    if (words.empty()) {
      words.push_back(joined);
    } else {
      words.back() = joined;
    }
    tapOpen = false;
    prefix = joined;
    glue = true;
    candCount = 0;
    typed = agentlink::KB_ERR_NONE;
    return;
  }
  if (!isLetter(cp) && !swipe) return;  // the layer key types nothing
  takeCands();
  if (c.typed == agentlink::KB_ERR_NONE) return;
  // The tap-run's best spelling replaces the word it typed before; a new run or a swipe appends
  // (after a symbol both glue on).
  const bool joins = (!swipe && tapOpen && !words.empty()) || glue;
  const std::string full = (joins ? prefix : std::string()) + c.cands[c.typed];
  if (joins) {
    words.back() = full;
  } else {
    prefix.clear();
    words.push_back(full);
  }
  glue = false;
  tapOpen = !swipe;  // a swipe is a whole word: the next tap starts a new one
}

void AgentKeysActivity::onPicked(const uint8_t index) {
  if (index >= candCount || words.empty()) return;
  words.back() = prefix + cands[index];
  typed = index;
  tapOpen = false;
}

void AgentKeysActivity::refused(const agentlink::CmdOutcome& out) {
  err = out.err == AL_RESULT_ERR_UNSUPPORTED ? Err::Unsupported : Err::Denied;
}

std::string AgentKeysActivity::composed() const {
  if (hasLine) return line;
  std::string out;
  for (const auto& w : words) {
    if (!out.empty()) out += ' ';
    out += w;
  }
  return out;
}

size_t AgentKeysActivity::wordCount() const {
  // Runs of non-spaces: the daemon's line may end in a space (after a space tap) or be empty.
  const std::string text = composed();
  size_t n = 0;
  bool inWord = false;
  for (const char ch : text) {
    const bool space = ch == ' ';
    if (!space && !inWord) ++n;
    inWord = !space;
  }
  return n;
}

uint32_t AgentKeysActivity::contentHash() const {
  agentlink::Fnv h;
  h.add(composed().c_str());
  h.byte(candCount);
  for (uint8_t i = 0; i < candCount; ++i) h.add(cands[i].c_str());
  h.byte(typed);
  h.byte(static_cast<uint8_t>(err));
  h.byte(holdHint ? 1 : 0);
  h.byte(needsYou ? 1 : 0);
  h.byte(symbols ? 1 : 0);
  h.byte(tilesShown ? 1 : 0);
  if (tilesShown) {
    const Link* link = agentlinksvc::link();
    for (uint8_t i = 0; i < tileCount(); ++i) h.add(link->kbTile(i));
  }
  return h.value();
}

void AgentKeysActivity::repaint() {
  shownHash = contentHash();
  requestUpdate();
}

void AgentKeysActivity::close(const bool sent) {
  if (Link* link = agentlinksvc::link()) {
    if (!closed) link->kbEnd(false);  // keep what was typed
  }
  closed = true;
  // Sent: the words as they were when Send went out (the daemon's next line is empty).
  LOG_INF("ALINK", "keys closed: kid %u, %s, %u words", static_cast<unsigned>(kid), sent ? "sent" : "back",
          static_cast<unsigned>(sent ? sendWords : wordCount()));
  ActivityResult r;
  r.isCancelled = !sent;
  setResult(std::move(r));
  finish();
}

void AgentKeysActivity::openRequest() {
  auto screen = makeUniqueNoThrow<AgentDetailActivity>(renderer, mappedInput, sid, true);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: request screen (%u bytes)", static_cast<unsigned>(sizeof(AgentDetailActivity)));
    return;
  }
  LOG_INF("ALINK", "keys: request of sid %u opened", static_cast<unsigned>(sid));
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { returned(); });
}

void AgentKeysActivity::returned() {
  down = false;
  const Link* link = agentlinksvc::link();
  RenderLock lock(*this);
  needsYou = link && link->model().attentionForSession(sid) != nullptr;
  if (!needsYou && err == Err::Denied) err = Err::None;  // answered: taps type again
  shownHash = contentHash();                             // the activity manager repaints this screen now
}

bool AgentKeysActivity::swipeableAt(const int key, const int x) const {
  return key >= 0 && !symbols && isLetter(keys[key].cp) && x >= BACK_EDGE_PX;
}

void AgentKeysActivity::sendSwipe(Link& link) {
  holdHint = false;
  // The touch rate, once: what a stroke is sampled at on this panel (the tester needs it).
  if (!rateLogged && path.durationMs() >= RATE_LOG_MIN_MS) {
    rateLogged = true;
    const uint32_t ms = path.durationMs();
    LOG_INF("ALINK", "keys: touch rate %u Hz (%u samples in %u ms, %u Hz moving), %u points kept",
            static_cast<unsigned>(path.samples() * 1000u / ms), static_cast<unsigned>(path.samples()),
            static_cast<unsigned>(ms), static_cast<unsigned>(path.moves() * 1000u / ms),
            static_cast<unsigned>(path.size()));
  }
  if (link.kbStroke(seq + 1, path.points(), path.size())) {
    ++seq;
    pendingCp[seq % PENDING] = CP_SWIPE;
  }
  LOG_DBG("ALINK", "keys: swipe seq %u, %u points, %u ms", static_cast<unsigned>(seq),
          static_cast<unsigned>(path.size()), static_cast<unsigned>(path.durationMs()));
}

uint8_t AgentKeysActivity::tileCount() const {
  const Link* link = agentlinksvc::link();
  const uint8_t n = link ? link->kbTileCount() : 0;
  return std::min<uint8_t>(n, TILE_COLS * TILE_ROWS);
}

void AgentKeysActivity::showTiles(const bool on) {
  tilesShown = on;
  holdHint = false;
}

int AgentKeysActivity::tileAt(const int x, const int y) const {
  if (!tilesShown || !tilesBox.contains(x, y)) return -1;
  const int cellW = (tilesBox.w + TILE_GAP) / TILE_COLS;
  const int cellH = (tilesBox.h + TILE_GAP) / TILE_ROWS;
  const int col = std::min(TILE_COLS - 1, (x - tilesBox.x) / cellW);
  const int row = std::min(TILE_ROWS - 1, (y - tilesBox.y) / cellH);
  const int i = row * TILE_COLS + col;
  return i < tileCount() ? i : -1;
}

bool AgentKeysActivity::underTiles(const Box& b) const {
  // By row, not by tilesBox's sides: the outer keys of the 10-key row and of ?12's row stick out
  // past the box's 16 px margins, and were drawn (and tappable) beside the tiles.
  return tilesShown && b.y < tilesBox.y + tilesBox.h && b.y + b.h > tilesBox.y;
}

int AgentKeysActivity::keyAt(const int x, const int y) const {
  if (tilesShown && tilesBox.contains(x, y)) return -1;  // the tiles cover the letter rows
  for (int i = 0; i < keyCount; ++i) {
    if (!underTiles(keys[i].box) && keys[i].box.contains(x, y)) return i;
  }
  return -1;
}

int AgentKeysActivity::candAt(const int x, const int y) const {
  if (tilesShown || !stripBox.contains(x, y)) return -1;
  return (x - stripBox.x) * static_cast<int>(agentlink::KB_MAX_CANDS) / stripBox.w;
}

void AgentKeysActivity::handleTouch() {
  if (!mappedInput.hasTouch()) return;
  Link* link = agentlinksvc::link();
  int x = 0, y = 0;
  if (!down && mappedInput.wasScreenTouchPressed(x, y)) {
    down = true;
    downX = lastX = x;
    downY = lastY = y;
    downAt = millis();
    downKey = keyAt(x, y);
    downCand = candAt(x, y);
    downTile = tileAt(x, y);
    downStrip = !tilesShown && stripBox.contains(x, y);
    downSwipeable = swipeableAt(downKey, x);
    path.begin(x, y);
  }
  // Every loop pass while the finger is down; nothing is drawn until it lifts.
  if (down && mappedInput.isScreenTouchHeld(x, y)) {
    lastX = x;
    lastY = y;
    path.add(x, y, static_cast<uint32_t>(millis() - downAt));
  }
  if (!down || !mappedInput.wasScreenTouchReleased()) return;
  down = false;
  path.finish();
  const unsigned long held = millis() - downAt;
  lastTapAt = millis();
  if (!link) return;
  if (downKey >= 0) {
    const Key& k = keys[downKey];
    const bool stillOn = k.box.contains(lastX, lastY);
    if (k.cp == CP_SEND) {
      if (!stillOn) return;
      if (held >= agentlink::KB_SEND_HOLD_MS) {
        holdHint = false;
        sendCmd = link->kbSend(static_cast<uint32_t>(held));
        sendWords = wordCount();
      } else {
        showTiles(false);  // the strip says to hold: let go too early, nothing sent
        holdHint = true;
      }
      return;
    }
    if (k.cp == CP_TILES) {
      if (stillOn && (tilesShown || tileCount() > 0)) showTiles(!tilesShown);
      return;
    }
    if (tilesShown) return;               // space is off under the tiles
    if (err == Err::Unsupported) return;  // the keys are off
    // Space has no gesture: a touch that starts on it is a space however the finger moved, sent as
    // a tap where it went down. A space must always end the word (core issue 20261207-45b6).
    const bool space = k.cp == agentlink::KB_CP_SPACE;
    const agentlink::StrokeKind kind =
        space ? agentlink::StrokeKind::Tap : agentlink::classifyStroke(downSwipeable, path.extent(), stillOn);
    if (kind == agentlink::StrokeKind::Ignore) return;
    if (kind == agentlink::StrokeKind::Swipe) {
      sendSwipe(*link);
      return;
    }
    if (k.cp == agentlink::KB_CP_LAYER) {
      symbols = !symbols;
      {
        RenderLock lock(*this);
        buildLayout();
      }
      sendLayout();
      return;
    }
    holdHint = false;
    if (k.cp == agentlink::KB_CP_BACKSPACE) {
      // From 0.27 a command: one character, or the word when held; below, a stroke like a letter.
      const agentlink::KbBackspace what = agentlink::kbBackspace(static_cast<uint32_t>(held), link->peerMinor());
      if (what != agentlink::KbBackspace::Stroke) {
        delCmd = link->kbDel(what == agentlink::KbBackspace::Word ? agentlink::KbDel::Word : agentlink::KbDel::Char);
        return;
      }
    }
    const int liftX = space ? downX : lastX;
    const int liftY = space ? downY : lastY;
    const agentlink::StrokePoint pts[2] = {
        {static_cast<int16_t>(downX), static_cast<int16_t>(downY), 0},
        {static_cast<int16_t>(liftX), static_cast<int16_t>(liftY), static_cast<uint16_t>(std::min(held, 65535UL))}};
    if (link->kbStroke(seq + 1, pts, 2)) {
      ++seq;
      pendingCp[seq % PENDING] = k.cp;
    }
    return;
  }
  // A tile: its text into the line, then the keys again (Send is held there, as for words).
  if (downTile >= 0 && tileAt(lastX, lastY) == downTile && err != Err::Unsupported) {
    replyCmd = link->kbReply(static_cast<uint8_t>(downTile));
    replyAt = millis();
    LOG_INF("ALINK", "keys: tile %d -> %u", downTile, static_cast<unsigned>(replyCmd));
    showTiles(false);
    return;
  }
  // A request waits: the strip (the needs-you disc) opens it.
  if (downStrip && needsYou && stripBox.contains(lastX, lastY)) {
    openRequest();
    return;
  }
  if (downCand >= 0 && candAt(lastX, lastY) == downCand && downCand < candCount && err == Err::None) {
    holdHint = false;
    pickIndex = static_cast<uint8_t>(downCand);
    pickCmd = link->kbPick(pickIndex);
  }
}

void AgentKeysActivity::loop() {
  Link* link = agentlinksvc::link();
  if (!link) {
    closed = true;  // nothing to close it on
    finish();
    return;
  }
  // A re-handshake: the daemon may have dropped the keyboard; open it again (same kid, so a
  // keyboard it kept keeps its words).
  if (link->welcomeCount() != welcomes && link->state() == agentlink::LinkState::Linked) {
    welcomes = link->welcomeCount();
    sendLayout();
  }
  const agentlink::CmdOutcome& out = link->lastOutcome();
  const bool waits = link->model().attentionForSession(sid) != nullptr;
  bool sent = false;
  if (consumed != link->kbCandsReceived() || (pickCmd && out.id == pickCmd) || (sendCmd && out.id == sendCmd) ||
      (delCmd && out.id == delCmd) || (replyCmd && out.id == replyCmd) || waits != needsYou) {
    RenderLock lock(*this);  // render() reads the composition
    if (waits != needsYou) {
      needsYou = waits;
      if (waits) showTiles(false);                        // the strip shows the needs-you disc
      if (!waits && err == Err::Denied) err = Err::None;  // answered: taps type again
    }
    if (consumed != link->kbCandsReceived()) {
      // Every answer in order: below 0.27 the composition is rebuilt from them. From 0.27 the
      // latest carries the line (queued taps get one answer, for the latest seq).
      while (consumed < link->kbCandsReceived()) {
        if (const agentlink::KbCands* c = link->kbCands(consumed)) apply(*c);
        ++consumed;
      }
      const char* l = link->kbLine();
      hasLine = l != nullptr;
      if (l) line = l;
    }
    if (pickCmd && out.id == pickCmd) {
      pickCmd = 0;
      if (!out.ok) {
        refused(out);
      } else if (!hasLine) {
        onPicked(pickIndex);  // from 0.27 the kb_cands before the result already says so
      }
    }
    if (delCmd && out.id == delCmd) {
      delCmd = 0;
      if (!out.ok) refused(out);
    }
    if (replyCmd && out.id == replyCmd) {
      replyCmd = 0;  // the kb_cands before the result carried the new line
      if (!out.ok) refused(out);
    }
    if (sendCmd && out.id == sendCmd) {
      sendCmd = 0;
      sent = out.ok;
      if (!out.ok) refused(out);
    }
  }
  // Not under the render lock: a BLE send can wait up to a second per fragment for buffers.
  if (relayout) {
    relayout = false;
    sendLayout();
  }
  if (sent) {
    close(true);
    return;
  }

  // Back: the key, the header chevron (its release ends a touch) or the edge swipe. A touch that
  // starts on a key (away from the edge: a word, or ?12 whose centre is inside the SDK's band) is
  // the keyboard's even where the SDK sees the edge swipe: its lift belongs to handleTouch, never to
  // both.
  const bool wordLifts = down && downKey >= 0 && downX >= BACK_EDGE_PX && mappedInput.wasScreenTouchReleased();
  if (!wordLifts && agentscreens::wentBack(mappedInput, backBox)) {
    close(false);
    return;
  }
  handleTouch();

  // No feedback per tap or swipe: the box and the candidates repaint once the touches pause, and
  // after a tile tap once the daemon answered it (one repaint for the keys and the new line).
  if (replyCmd && millis() - replyAt >= REPLY_WAIT_MS) replyCmd = 0;
  if (!down && !replyCmd && millis() - lastTapAt >= PAUSE_MS && contentHash() != shownHash) repaint();
}

void AgentKeysActivity::render(RenderLock&&) {
  renderer.clearScreen();
  backBox = agentscreens::drawHeader(renderer, repo.c_str(), &agentglyph::keyboard28);

  // What is typed: the last lines that fit, the word a pick would replace bold and underlined.
  renderer.drawRoundedRect(textBox.x, textBox.y, textBox.w, textBox.h, 2, 12, true);
  const int font = agentscreens::BODY_FONT_ID;
  const int lineH = renderer.getLineHeight(font);
  const int innerW = textBox.w - 32;
  const int maxLines = std::max(1, (textBox.h - 28) / lineH);
  const std::string text = composed();
  // The line ends in a space after a space tap (core issue 20261207-0ffb): the next word's place.
  const bool spaced = !text.empty() && text.back() == ' ';
  const std::vector<std::string> lines = agentscreens::wrapLines(renderer, font, text, innerW, 64);
  const int first = std::max(0, static_cast<int>(lines.size()) - maxLines);
  int y = textBox.y + 14;
  for (int i = first; i < static_cast<int>(lines.size()); ++i, y += lineH) {
    const std::string& line = lines[i];
    const bool last = i + 1 == static_cast<int>(lines.size());
    const size_t cut = line.rfind(' ');
    // After a space tap: the words, then a short bar where the next word goes.
    if (last && spaced) {
      renderer.drawText(font, textBox.x + 16, y, line.c_str());
      const int sw = renderer.getSpaceWidth(font);
      const int bx = std::min(textBox.x + 16 + (line.empty() ? 0 : renderer.getTextWidth(font, line.c_str()) + sw),
                              textBox.x + textBox.w - 16 - 2 * sw);
      renderer.fillRect(bx, y + renderer.getFontAscenderSize(font) + 4, 2 * sw, 3, true);
      continue;
    }
    // The current word (after the last space) while a tap run or its candidates are open.
    if (!last || candCount == 0 || text.empty()) {
      renderer.drawText(font, textBox.x + 16, y, line.c_str());
      continue;
    }
    const std::string head = cut == std::string::npos ? std::string() : line.substr(0, cut + 1);
    const std::string word = cut == std::string::npos ? line : line.substr(cut + 1);
    const int hx = textBox.x + 16;
    // getTextWidth drops a trailing space: measure the head without it and add the space.
    const int wx = hx + (head.empty() ? 0
                                      : renderer.getTextWidth(font, head.substr(0, head.size() - 1).c_str()) +
                                            renderer.getSpaceWidth(font));
    if (!head.empty()) renderer.drawText(font, hx, y, head.c_str());
    renderer.drawText(font, wx, y, word.c_str(), true, EpdFontFamily::BOLD);
    const int ww = renderer.getTextWidth(font, word.c_str(), EpdFontFamily::BOLD);
    renderer.fillRect(wx, y + renderer.getFontAscenderSize(font) + 4, ww, 3, true);
  }

  // The candidates, or why there are none; or, in their place and the letter rows', the tiles.
  const Box& s = stripBox;
  if (!tilesShown) renderer.drawRoundedRect(s.x, s.y, s.w, s.h, 2, 12, true);
  if (tilesShown) {
    drawTiles();
  } else if (err == Err::Unsupported) {
    agentscreens::drawGlyph(renderer, agentglyph::monitor_off28, s.x + (s.w - 28) / 2, s.y + (s.h - 28) / 2);
  } else if (needsYou) {
    // A request or question waits for this session: a tap here opens it.
    agentscreens::drawGlyph(renderer, agentglyph::wait44, s.x + (s.w - 44) / 2, s.y + (s.h - 44) / 2);
  } else if (err == Err::Denied) {
    agentscreens::drawGlyph(renderer, agentglyph::cross36, s.x + (s.w - 36) / 2, s.y + (s.h - 36) / 2);
  } else if (holdHint) {
    const char* hold = tr(STR_AGENTS_HOLD);
    const int w = renderer.getTextWidth(UI_12_FONT_ID, hold, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, s.x + (s.w - w) / 2, s.y + (s.h - renderer.getLineHeight(UI_12_FONT_ID)) / 2, hold,
                      true, EpdFontFamily::BOLD);
  } else {
    const int cellW = s.w / static_cast<int>(agentlink::KB_MAX_CANDS);
    const int maxW = cellW - 12;
    // A long candidate steps the font down, as tile names do; one that still does not fit is cut
    // keeping its end ("in…ational" beside "in…rmation"): candidates share their start.
    constexpr int CAND_FONTS[] = {UI_12_FONT_ID, UI_10_FONT_ID, SMALL_FONT_ID};
    for (uint8_t i = 0; i < candCount; ++i) {
      const bool isTyped = i == typed;
      const auto style = isTyped ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
      int font = CAND_FONTS[0];
      for (const int f : CAND_FONTS) {
        font = f;
        if (renderer.getTextWidth(f, cands[i].c_str(), style) <= maxW) break;
      }
      const std::string t = agentscreens::middleCut(renderer, font, cands[i].c_str(), maxW, isTyped, true);
      const int tw = renderer.getTextWidth(font, t.c_str(), style);
      const int ch = renderer.getLineHeight(font);
      const int cx = s.x + i * cellW;
      renderer.drawText(font, cx + (cellW - tw) / 2, s.y + (s.h - ch) / 2, t.c_str(), true, style);
      if (isTyped) renderer.fillRect(cx + 6, s.y + s.h - 6, cellW - 12, 4, true);
    }
  }

  // The keys.
  const int lh = renderer.getLineHeight(UI_12_FONT_ID);
  for (int i = 0; i < keyCount; ++i) {
    const Key& k = keys[i];
    const Box& b = k.box;
    // Under the tiles: no letter row and no space; the tiles key (as the keyboard) and Send stay.
    if (underTiles(b) || (tilesShown && k.cp == agentlink::KB_CP_SPACE)) continue;
    if (k.cp == CP_SEND) {
      renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 8, Color::Black);
      agentscreens::drawGlyph(renderer, agentglyph::send34, b.x + (b.w - 34) / 2, b.y + (b.h - 34) / 2, false);
      continue;
    }
    renderer.drawRoundedRect(b.x, b.y, b.w, b.h, 2, 8, true);
    if (k.cp == CP_TILES) {
      const agentglyph::Glyph& g = tilesShown ? agentglyph::keyboard30 : agentglyph::bolt30;
      agentscreens::drawGlyph(renderer, g, b.x + (b.w - 30) / 2, b.y + (b.h - 30) / 2);
    } else if (k.cp == agentlink::KB_CP_BACKSPACE) {
      agentscreens::drawGlyph(renderer, agentglyph::backspace30, b.x + (b.w - 30) / 2, b.y + (b.h - 30) / 2);
    } else if (k.cp != agentlink::KB_CP_SPACE) {
      char label[4] = {static_cast<char>(k.cp), '\0', '\0', '\0'};
      if (k.cp == agentlink::KB_CP_LAYER) snprintf(label, sizeof(label), "%s", symbols ? "abc" : "?12");
      const int w = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, b.x + (b.w - w) / 2, b.y + (b.h - lh) / 2, label, true, EpdFontFamily::BOLD);
    }
    if (err == Err::Unsupported) agentscreens::drawHatch(renderer, Box{b.x + 3, b.y + 3, b.w - 6, b.h - 6});
  }
  renderer.displayBuffer(agentscreens::nextRefresh(paintsUntilHalf));
}

void AgentKeysActivity::drawTiles() const {
  const Link* link = agentlinksvc::link();
  if (!link) return;
  const int tileW = (tilesBox.w - (TILE_COLS - 1) * TILE_GAP) / TILE_COLS;
  const int tileH = (tilesBox.h - (TILE_ROWS - 1) * TILE_GAP) / TILE_ROWS;
  const int wordFont = UI_10_FONT_ID;
  const int wordH = renderer.getLineHeight(wordFont);
  // Too short for the word under the glyph (landscape): the glyph alone; shorter still, the word.
  const bool wordUnder = tileH >= TILE_GLYPH + 4 + wordH + 8;
  const bool glyphFits = tileH >= TILE_GLYPH + 8 && tileW >= TILE_GLYPH + 8;
  for (uint8_t i = 0; i < tileCount(); ++i) {
    const int x = tilesBox.x + (i % TILE_COLS) * (tileW + TILE_GAP);
    const int y = tilesBox.y + (i / TILE_COLS) * (tileH + TILE_GAP);
    renderer.drawRoundedRect(x, y, tileW, tileH, 2, 12, true);
    const char* id = link->kbTile(i);
    const agentglyph::Glyph* g = glyphFits ? tileGlyph(id) : nullptr;
    if (!g) {
      const std::string w = agentscreens::middleCut(renderer, UI_12_FONT_ID, id, tileW - 16, true);
      const int tw = renderer.getTextWidth(UI_12_FONT_ID, w.c_str(), EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, x + (tileW - tw) / 2, y + (tileH - renderer.getLineHeight(UI_12_FONT_ID)) / 2,
                        w.c_str(), true, EpdFontFamily::BOLD);
      continue;
    }
    const int contentH = wordUnder ? TILE_GLYPH + 4 + wordH : TILE_GLYPH;
    const int gy = y + (tileH - contentH) / 2;
    agentscreens::drawGlyph(renderer, *g, x + (tileW - TILE_GLYPH) / 2, gy);
    if (!wordUnder) continue;
    const std::string w = agentscreens::middleCut(renderer, wordFont, id, tileW - 16, false);
    const int tw = renderer.getTextWidth(wordFont, w.c_str());
    renderer.drawText(wordFont, x + (tileW - tw) / 2, gy + TILE_GLYPH + 4, w.c_str());
  }
}
#endif
