#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>
#include <AgentLink/Repaint.h>
#include <AgentLink/Stroke.h>

#include <cstdint>
#include <string>
#include <vector>

#include "AgentScreens.h"
#include "activities/Activity.h"

// Tap or swipe to type into a session's terminal (design canvas frame 11; core PROTOCOL.md §6a,
// KEYS).
//
// The device draws a QWERTY keyboard and sends its key rectangles (kb_start) and each touch as a
// stroke (kb_stroke); the daemon spells the word being tapped, or decodes a swipe, types its best
// guess into the terminal (Kitty) and answers up to four candidates (kb_cands). A tap on a candidate swaps it in
// (kb_pick). `?12` switches to digits and symbols on the device, which sends kb_start again with
// the same kid. Send is held 1 s (the daemon's guard); accepted, the keyboard closes keeping what
// was typed (kb_end 0) and the screen goes back to the session. Back closes it the same way.
//
// Backspace: from proto 0.27 a tap erases one character (cmd kb_del arg 1) and a press of 600 ms
// or more the word (arg 0); below, it is a stroke on the 0x08 key, which erases the word.
//
// Quick replies (proto 0.28): the daemon sends its tiles when the keyboard opens (kb_replies). The
// bolt key left of space swaps the strip and the letter rows for a 2 x 4 grid of tiles, each a glyph
// with its word under it (the word alone for an id with no glyph here); the keyboard key there swaps
// back. A tap on a tile asks the daemon to put its text into the line (cmd kb_reply, by index: the
// device never sends text), and the keys come back, so Send is held as for typed words. Device-only:
// the toggle sends no kb_start. The swap and the line show in one repaint at the pause, once the
// daemon answered the tap.
//
// A request or question open for the session (the daemon then refuses typing) puts the needs-you
// disc in the candidate strip; a tap on the strip opens the request (AgentDetailActivity) over
// the keyboard, which comes back once it is answered. In answer mode (a question's own keyboard,
// below) the question being answered is open by design, so its own attention never puts up the
// disc.
//
// Touches (agentlink::StrokePath, classifyStroke): the path is sampled every loop pass while the
// finger is down. On lift, an extent under 18 px is a tap (on its key, as before); a longer one
// that started on a letter key (letters layer, not within BACK_EDGE_PX of the left edge) is one
// word: the whole path in one kb_stroke, which the daemon decodes and types after a space. A drag
// from space, ⌫, ?12, Send, a symbol or the strip does nothing (so the ⌫ and Send holds stay).
//
// Editing any word (proto 0.32, kb_sel/kb_text): a tap on a word in the text box selects it (the
// candidate strip then shows its candidates plus a Delete cell, and the word is drawn inverted); a
// tap on the selected word again, or on empty text-box space, clears it. A kb_sel is sent only
// once nothing else of ours is unanswered (so byte offsets stay in step with the daemon). Holding
// the text box 600 ms or more opens AgentReviewActivity, a full-screen read of the whole
// composition with its own paging and word taps; the keyboard stays open underneath it.
//
// Answer keyboards (proto 0.32): a question form opens one with the other constructor, to compose
// its typed answer (kb_start rid/qi). Send reads Done and is a tap, not a hold; once the daemon
// accepts it, it keeps the draft and closes the keyboard itself. This screen detects that the same
// way it detects an ordinary Send succeeding (the kb_send outcome's ok), then finishes back to the
// form; its own kb_end call on the way out is a harmless no-op by then (the daemon's copy is
// already gone). Back (kb_end false) keeps the draft as typed so far.
//
// The panel: the keyboard is drawn once on entry (a half refresh). Taps and swipes give no
// feedback of their own (no trail): the text box and the candidates repaint (one fast refresh)
// only once ~500 ms have passed since the last touch and what they show changed. The text box shows the daemon's
// composition: kb_cands.line from a daemon with proto 0.27 (the latest only: queued taps are answered once), otherwise
// rebuilt from each kb_cands in order (the daemon owns the words; the device never sends text).
class AgentKeysActivity final : public Activity {
 public:
  AgentKeysActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid);
  // An answer keyboard (proto 0.32): composes request `rid`'s typed answer to question `qi`.
  AgentKeysActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid, uint32_t rid, uint8_t qi);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

 private:
  enum class Err : uint8_t { None, Denied, Unsupported };
  struct Key {
    uint16_t cp = 0;
    agentscreens::Box box;
  };
  static constexpr size_t MAX_KEYS = agentlink::KB_MAX_KEYS;
  static constexpr size_t PENDING = 32;         // taps not yet answered, by seq
  static constexpr uint16_t CP_SEND = 0xFFFF;   // drawn here, never in kb_start: Send is a hold
  static constexpr uint16_t CP_SWIPE = 0xFFFE;  // in pendingCp: the stroke was a swipe
  static constexpr uint16_t CP_TILES = 0xFFFD;  // drawn here, never in kb_start: keys <-> tiles
  static constexpr int TILE_COLS = 2;
  static constexpr int TILE_ROWS = 4;
  static constexpr unsigned long TEXT_HOLD_MS = 600;  // holding the text box opens the review
  static constexpr int64_t NO_WORD_HIT = INT64_MIN;   // textHitAt(): selecting isn't possible here

  void buildLayout();
  bool sendLayout();
  // Mirrors one kb_cands into the composition.
  void apply(const agentlink::KbCands& c);
  void onPicked(uint8_t index);
  // Takes a command's refusal (kb_pick, kb_del, kb_send).
  void refused(const agentlink::CmdOutcome& out);
  void openRequest();
  // Back from the request: what the panel will show.
  void returned();
  void handleTouch();
  // A drag from key `key` started at x would be a word (a letter, away from the back edge).
  bool swipeableAt(int key, int x) const;
  void sendSwipe(agentlink::Link& link);
  void close(bool sent);
  int keyAt(int x, int y) const;
  // The key's row is covered by the tiles while they are shown (the letter rows).
  bool underTiles(const agentscreens::Box& b) const;
  int candAt(int x, int y) const;
  // The Delete cell, right of the candidates, while a word is selected.
  bool deleteAt(int x, int y) const;
  // The tile under a touch while the tiles are shown, else -1.
  int tileAt(int x, int y) const;
  uint8_t tileCount() const;
  void showTiles(bool on);
  void drawTiles() const;
  uint32_t contentHash() const;
  void repaint();
  std::string composed() const;
  size_t wordCount() const;
  // A daemon this new (kbSelecting()) and the latest kb_cands carried the composition's length: the
  // shown line's place in it is known, so a word in it can be hit-tested.
  bool selectable() const;
  // Nothing of ours (a pick, a delete, a stroke, Send, a tile, a select) is still unanswered: a
  // kb_sel can go out now and its offsets will match what the daemon has.
  bool selBusy() const;
  // The absolute byte offset (in the whole composition) of the word under (x, y) in the text box:
  // NO_WORD_HIT when !selectable() or outside the box; -1 for a tap on empty text-box space (clears
  // the selection); else the word's first byte.
  int64_t textHitAt(int x, int y) const;
  void openReview();
  // Back from the review (isCancelled) just refreshes; a send there (!isCancelled) closes this
  // screen the same way its own Send does.
  void returnedFromReview(const ActivityResult& result);

  uint32_t sid;
  // An answer keyboard (proto 0.32): the request and question this keyboard composes. ansRid == 0
  // outside answer mode (a model attention never has rid 0).
  bool answering = false;
  uint32_t ansRid = 0;
  uint8_t ansQi = 0;
  // An answer keyboard's kb_start, not yet answered: an unknown rid (stale) or a non-typed
  // question/bad qi (denied) can still refuse it after kbStartAnswer() granted a local id (the
  // device's attention model raced the daemon's) -- closes this screen the same as Back, no draft.
  uint32_t startCmd = 0;
  uint32_t kid = 0;
  uint32_t seq = 0;
  uint32_t consumed = 0;  // kb_cands taken from the link
  uint32_t welcomes = 0;
  bool symbols = false;
  uint16_t pendingCp[PENDING] = {};

  // The composition as the daemon sends it (proto 0.27): kb_cands.line. `hasLine` once one came.
  bool hasLine = false;
  std::string line;
  // Below 0.27, the composition as the daemon keeps it (keys.rs), rebuilt here: its words,
  // whether the next letter tap extends the last word, and the symbol-glued prefix a pick keeps.
  std::vector<std::string> words;
  bool tapOpen = false;
  bool glue = false;
  std::string prefix;
  // The latest kb_cands' selection fields (proto 0.32): the whole composition's length and the
  // selected word's byte range in it (selLen 0 = no word selected). With a selection, `cands`
  // above holds the selected word's candidates, not the last-typed word's.
  bool compHasTl = false;
  uint32_t compTl = 0;
  uint32_t selOff = 0;
  uint32_t selLen = 0;
  uint32_t selCmd = 0;     // kb_sel sent, not yet answered
  uint32_t strokeSeq = 0;  // a stroke/swipe sent (its seq), not yet answered; 0 = none outstanding
  std::string cands[agentlink::KB_MAX_CANDS];
  uint8_t candCount = 0;
  uint8_t typed = agentlink::KB_ERR_NONE;
  Err err = Err::None;
  bool holdHint = false;  // Send let go before 1 s
  bool relayout = false;  // the daemon lost the keyboard (stale): send kb_start again
  bool needsYou = false;  // a request or question waits for this session: taps are refused

  uint32_t pickCmd = 0;
  uint8_t pickIndex = 0;
  uint32_t sendCmd = 0;
  size_t sendWords = 0;  // words in the line when Send went out, for the log
  uint32_t delCmd = 0;
  uint32_t replyCmd = 0;  // a tile tap the daemon has not answered: selBusy() blocks kb_sel on it
  unsigned long replyAt = 0;
  bool replyWait = false;   // display-only: gives up waiting to repaint after REPLY_WAIT_MS
  bool tilesShown = false;  // the tiles in place of the strip and the letter rows

  // Touch.
  bool down = false;
  int downKey = -1;
  int downCand = -1;
  int downTile = -1;
  bool downStrip = false;
  bool downText = false;       // the touch-down was inside the text box
  bool downDelete = false;     // the touch-down was on the Delete cell
  bool downSwipeable = false;  // swipeableAt() at touch-down
  agentlink::StrokePath path;  // 1.2 KB: the touch being drawn
  int downX = 0, downY = 0, lastX = 0, lastY = 0;
  unsigned long downAt = 0;
  unsigned long lastTapAt = 0;

  // Layout and what the panel shows.
  Key keys[MAX_KEYS];
  int keyCount = 0;
  agentscreens::Box textBox;
  agentscreens::Box stripBox;
  agentscreens::Box tilesBox;  // the strip and the letter rows: where the tiles go
  agentscreens::Box backBox;
  std::string repo;
  uint32_t shownHash = 0;
  bool closed = false;
};
#endif
