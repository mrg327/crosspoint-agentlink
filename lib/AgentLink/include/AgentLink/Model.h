#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/agentlink_names.h"

// The device's copy of the daemon's state, bounded: at most MAX_SESSIONS sessions and MAX_ATTENTIONS
// waiting requests (build flags: 8 and 2 by default, for a board without PSRAM; the X4 Pro sets 15 and 4). String caps
// are the protocol's own limits (CDDL comments) or the caps.tc limits below, plus the terminator, so text from the
// daemon is normally kept whole; a longer one is cut on a UTF-8 boundary.
namespace agentlink {

#ifndef AGENTLINK_MAX_SESSIONS
#define AGENTLINK_MAX_SESSIONS 8
#endif
#ifndef AGENTLINK_MAX_ATTENTIONS
#define AGENTLINK_MAX_ATTENTIONS 2
#endif
constexpr size_t MAX_SESSIONS = AGENTLINK_MAX_SESSIONS;
constexpr size_t MAX_ATTENTIONS = AGENTLINK_MAX_ATTENTIONS;
static_assert(MAX_SESSIONS >= 1 && MAX_SESSIONS <= 32, "Model::ordered indexes sessions with a uint8_t");
constexpr size_t MAX_OPTS = 4;
// An agent's questions (attention qs): told to the daemon in hello caps.ql (proto 0.32). 4 x 4 by default;
// the X4 Pro sets 6 x 6. Each option's description keeps QUESTION_DESC_CAP - 1 bytes (1: none kept).
#ifndef AGENTLINK_MAX_QUESTIONS
#define AGENTLINK_MAX_QUESTIONS 4
#endif
#ifndef AGENTLINK_MAX_QUESTION_OPTS
#define AGENTLINK_MAX_QUESTION_OPTS 4
#endif
#ifndef AGENTLINK_QUESTION_DESC_CAP
#define AGENTLINK_QUESTION_DESC_CAP 1
#endif
constexpr size_t MAX_QUESTIONS = AGENTLINK_MAX_QUESTIONS;
constexpr size_t MAX_QUESTION_OPTS = AGENTLINK_MAX_QUESTION_OPTS;
constexpr size_t QUESTION_DESC_CAP = AGENTLINK_QUESTION_DESC_CAP;
static_assert(MAX_QUESTIONS >= 1 && MAX_QUESTIONS <= 8, "answer picks and tx are 8-bit masks");
static_assert(MAX_QUESTION_OPTS >= 2 && MAX_QUESTION_OPTS <= 8, "a pick is an 8-bit mask");

// Text limits, in UTF-8 bytes, told to the daemon in hello caps.tc (proto 0.33). The defaults are the
// protocol's; a board that shows more raises some (each at most 4x its default). The charset is
// AL_CHARSET_LATIN1 (folded text, as before 0.33) or AL_CHARSET_UNICODE (text as the agent wrote it).
#ifndef AGENTLINK_TC_CHARSET
#define AGENTLINK_TC_CHARSET 0
#endif
#ifndef AGENTLINK_TC_TITLE
#define AGENTLINK_TC_TITLE 40
#endif
#ifndef AGENTLINK_TC_TEXT
#define AGENTLINK_TC_TEXT 160
#endif
#ifndef AGENTLINK_TC_OPT
#define AGENTLINK_TC_OPT 24
#endif
#ifndef AGENTLINK_TC_AH
#define AGENTLINK_TC_AH 16
#endif
#ifndef AGENTLINK_TC_AQ
#define AGENTLINK_TC_AQ 160
#endif
#ifndef AGENTLINK_TC_AL
#define AGENTLINK_TC_AL 48
#endif
#ifndef AGENTLINK_TC_AD
#define AGENTLINK_TC_AD 120
#endif
#ifndef AGENTLINK_TC_REPO
#define AGENTLINK_TC_REPO 32
#endif
#ifndef AGENTLINK_TC_BR
#define AGENTLINK_TC_BR 32
#endif
#ifndef AGENTLINK_TC_SUM
#define AGENTLINK_TC_SUM 80
#endif
#ifndef AGENTLINK_TC_SQ
#define AGENTLINK_TC_SQ 120
#endif
// caps.tc keys 1..11, in key order.
enum TextField : uint8_t {
  TC_TITLE,
  TC_TEXT,
  TC_OPT,
  TC_AH,
  TC_AQ,
  TC_AL,
  TC_AD,
  TC_REPO,
  TC_BR,
  TC_SUM,
  TC_SQ,
  TC_FIELDS
};
constexpr uint16_t TC_DEFAULT[TC_FIELDS] = {40, 160, 24, 16, 160, 48, 120, 32, 32, 80, 120};
constexpr uint16_t TC_LIMIT[TC_FIELDS] = {AGENTLINK_TC_TITLE, AGENTLINK_TC_TEXT, AGENTLINK_TC_OPT, AGENTLINK_TC_AH,
                                          AGENTLINK_TC_AQ,    AGENTLINK_TC_AL,   AGENTLINK_TC_AD,  AGENTLINK_TC_REPO,
                                          AGENTLINK_TC_BR,    AGENTLINK_TC_SUM,  AGENTLINK_TC_SQ};
constexpr uint8_t TC_CHARSET = AGENTLINK_TC_CHARSET;
constexpr bool tcLimitsValid() {
  for (int i = 0; i < TC_FIELDS; ++i) {
    if (TC_LIMIT[i] < 1 || TC_LIMIT[i] > 4 * TC_DEFAULT[i]) return false;
  }
  return true;
}
static_assert(tcLimitsValid(), "each caps.tc limit is 1..4x its default");
static_assert(TC_CHARSET == AL_CHARSET_LATIN1 || TC_CHARSET == AL_CHARSET_UNICODE, "caps.tc cs");
static_assert(QUESTION_DESC_CAP >= 1 && QUESTION_DESC_CAP <= TC_LIMIT[TC_AD] + 1, "ask_opt d is <= tc ad bytes");
constexpr size_t DETAIL_MAX = 4096;
constexpr size_t MAX_REPLIES = 3;  // session.rp: the agent's suggested answers to its question
constexpr size_t GRAPH_MAX_NODES = 64;
constexpr size_t GRAPH_MAX_LANES = 8;

// Copies at most cap - 1 bytes, cut on a UTF-8 character boundary, always terminated.
// Returns false when the text was cut.
bool copyText(char* dst, size_t cap, const char* src, size_t len);

// What a tool call did, for the session screen's step glyphs. Device-side: from the tool name.
enum class Step : uint8_t { None, Edit, Run, Read, Search, Web, Other };
Step stepOf(const char* tool);
constexpr size_t MAX_STEPS = 3;

// A step's outcome (session key 16): absent while it runs.
enum class StepOk : uint8_t { Running, Ok, Failed };

// The turn's figures (session keys 30-34, DONE-SUMMARY.md): which of them the daemon knows.
enum : uint8_t { TURN_FC = 1 << 0, TURN_LA = 1 << 1, TURN_LR = 1 << 2, TURN_TP = 1 << 3, TURN_DUR = 1 << 4 };
struct TurnFigures {
  uint8_t has = 0;   // TURN_* bits; 0 = no figures
  bool tp = false;   // with TURN_TP: the last test run passed
  uint16_t fc = 0;   // files changed
  uint32_t la = 0;   // lines added
  uint32_t lr = 0;   // lines removed
  uint32_t dur = 0;  // seconds, prompt to stop
  bool operator==(const TurnFigures& o) const {
    return has == o.has && tp == o.tp && fc == o.fc && la == o.la && lr == o.lr && dur == o.dur;
  }
};

constexpr uint8_t CTX_UNKNOWN = 255;
constexpr int16_t EXIT_NONE = -1;

struct Session {
  uint32_t sid = 0;
  uint32_t tst = 0;  // last state change (unix)
  uint8_t agent = AL_AGENT_OTHER;
  uint8_t state = AL_SESS_STATE_IDLE;
  uint8_t sub = 0;                    // input_sub when state == input
  uint8_t ctx = CTX_UNKNOWN;          // context window used, percent; CTX_UNKNOWN = none
  uint8_t pm = AL_PERM_MODE_DEFAULT;  // permission mode (key 23)
  uint8_t prs = AL_PR_STATE_NONE;     // the pull request's review state (key 25)
  uint8_t rpCount = 0;                // suggested replies held in rp (key 18); 0 = none
  StepOk ok = StepOk::Running;        // step n's outcome (key 16)
  bool ntf = false;                   // notify when done armed (key 14)
  int16_t exit = EXIT_NONE;           // a job's exit status (key 20); EXIT_NONE = none
  uint16_t n = 0;                     // tool steps in the current turn (key 15)
  uint32_t t0 = 0;                    // start (unix; key 7)
  uint32_t snz = 0;                   // snoozed until (unix; key 13); 0 = not snoozed
  uint32_t eta = 0;                   // a job's expected run time in s (key 19); 0 = unknown
  uint32_t pr = 0;                    // the branch's open pull request (key 24); 0 = none
  TurnFigures turn;                   // keys 30-34
  // The last steps, newest first, recorded on the device as tool calls arrive; stepAt is unix
  // seconds (0 = unknown).
  Step steps[MAX_STEPS] = {};
  uint32_t stepAt[MAX_STEPS] = {};
  char repo[TC_LIMIT[TC_REPO] + 1] = {};
  char tool[25] = {};
  char sum[TC_LIMIT[TC_SUM] + 1] = {};
  char q[TC_LIMIT[TC_SQ] + 1] = {};
  char hostName[17] = {};
  char br[TC_LIMIT[TC_BR] + 1] = {};  // branch (key 5)
  char mdl[17] = {};                  // the model's short name (key 22); "" = unknown
  char rp[MAX_REPLIES][25] = {};      // suggested replies (key 18)
  char qd[49] = {};                   // the queued message's start (key 35); "" = none
  // The agent's last message (proto 0.18, keys 36-38): its id (0 = none), its length as cleaned
  // and its start (≤ 160 bytes; "" under privacy meta while ll still says one exists).
  uint32_t lm = 0;
  uint32_t ll = 0;
  char lp[161] = {};
  // The daemon's `seen` (key 10): false from the entry into done / error until an `ack` from any
  // device. True when unknown, so a session never looks unread for want of the key.
  bool seen = true;
  // Device-side, for the done banner. `finished`: this link watched the session enter done / error
  // through a session delta, numbered in arrival order (0 = it did not: it was first seen finished,
  // or entered it in a snapshot). `hush`: that delta carried hush (key 26; the user was at that
  // terminal). Both are kept while the session stays in done / error and reset when it leaves.
  uint32_t finished = 0;
  bool hush = false;
  // The error that ended the turn (proto 0.31, key 39): kept through the ack's idle until the next
  // prompt clears it; "" = none ("…" under privacy meta).
  char er[121] = {};
  // Device-side. `failedTurn`: this link saw the turn end in error (state error, or `er`), kept until a
  // new turn starts (state work or start), so an acknowledged failure still shows. `pcWhy`: the last
  // request of this session left the device because it expired (AL_CLEAR_WHY_EXPIRED) or was handed
  // to the PC (AL_CLEAR_WHY_HANDED_BACK); 0 otherwise. Kept while the session stays in input.
  bool failedTurn = false;
  uint8_t pcWhy = 0;
  // Its last request was answered (here, on another device or on the PC) or withdrawn: nothing
  // waits on the terminal, and an input state is stale until the daemon's next delta (a daemon
  // before core's leave-input fix kept it until the session's next hook event). Kept while the
  // session stays in input.
  bool answered = false;
};

// The session waits on its terminal with nothing to answer here: in input, no request of it held
// (handed back, expired, or never held), and its last one not answered. The owner answers on the PC.
// The state the screens show: an idle session whose last turn failed still shows failed, until a new
// turn starts (Session::failedTurn).
inline uint8_t shownState(const Session& s) {
  return s.state == AL_SESS_STATE_IDLE && s.failedTurn ? static_cast<uint8_t>(AL_SESS_STATE_ERROR) : s.state;
}

inline bool waitsOnPc(const Session& s, const bool hasRequest) {
  return s.state == AL_SESS_STATE_INPUT && !hasRequest && !s.answered;
}

inline bool isFinished(const uint8_t state) { return state == AL_SESS_STATE_DONE || state == AL_SESS_STATE_ERROR; }

// ask_q qk (proto 0.32): how a question is answered.
enum class QuestionKind : uint8_t { Choice = 0, Bool = 1, Text = 2, Number = 3 };

struct Question {
  char header[TC_LIMIT[TC_AH] + 1] = {};
  char text[TC_LIMIT[TC_AQ] + 1] = {};
  char opts[MAX_QUESTION_OPTS][TC_LIMIT[TC_AL] + 1] = {};
  char descs[MAX_QUESTION_OPTS][QUESTION_DESC_CAP] = {};
  char defText[49] = {};  // dt: a text or number question's default
  uint8_t optCount = 0;
  bool multi = false;
  QuestionKind kind = QuestionKind::Choice;
  uint8_t defPicks = 0;  // df: the options picked by default
  bool other = false;    // ot: a typed answer is allowed besides the options

  // Answered on the keyboard: always for text and number, by choice for "Other".
  bool typed() const { return kind == QuestionKind::Text || kind == QuestionKind::Number || other; }
  bool typedOnly() const { return kind == QuestionKind::Text || kind == QuestionKind::Number; }
};

struct Attention {
  uint32_t rid = 0;
  uint32_t sid = 0;
  uint32_t textLen = 0;    // full text length when `text` is a preview (key 11); 0 = text is whole
  uint32_t expUnix = 0;    // 0 = none
  uint32_t leftMs = 0;     // answer window left on arrival; 0 = none
  uint32_t arrivedMs = 0;  // device clock at arrival, for the window countdown
  uint8_t kind = AL_ATT_KIND_APPROVAL;
  uint8_t acts = 0;       // bit per action value
  uint8_t grantMask = 0;  // bit i: opts[i] grants permission (hold to commit)
  uint8_t optCount = 0;
  uint8_t questionCount = 0;
  uint8_t ruleScope = 0;
  bool hasRule = false;
  bool ruleWide = false;
  bool hush = false;    // key 12: the user is at its terminal: no banner, no glow (PRESENCE.md)
  uint8_t rv = 0;       // a review body to read (key 17): AL_REVIEW_KIND_*; 0 = none
  uint32_t rl = 0;      // its length in bytes (key 18)
  uint32_t addN = 0;    // lines the edit adds (key 20, with a diff)
  uint32_t delN = 0;    // lines it removes (key 21)
  char note[121] = {};  // the agent's own description of the call (key 19); "" = none
  char title[TC_LIMIT[TC_TITLE] + 1] = {};
  char text[TC_LIMIT[TC_TEXT] + 1] = {};
  char opts[MAX_OPTS][TC_LIMIT[TC_OPT] + 1] = {};
  char rule[161] = {};
  Question questions[MAX_QUESTIONS];

  bool offers(const uint8_t action) const { return action < 8 && (acts & (1u << action)) != 0; }
};

// Records a step at the front of the session's history.
void pushStep(Session& s, Step step, uint32_t atUnix);

// Higher sorts first in the session list: waiting, failed, working, finished, idle.
int sessionRank(const Session& s);

class Model {
 public:
  void clear();

  // Snapshot: sessions not seen between begin and end are removed.
  void beginSnapshot();
  void endSnapshot();
  // Returns the slot for `sid`, inserting a reset one when absent (and `create`); nullptr when the
  // model is full and the session cannot displace a lower-ranked one.
  Session* sessionFor(uint32_t sid, bool create, int rankHint);
  const Session* find(uint32_t sid) const;
  void markSeen(const Session* s);
  void removeSession(uint32_t sid);

  Attention* addAttention(uint32_t rid);  // nullptr when full (overflow is recorded)
  void clearAttention(uint32_t rid);
  void clearAttentions();
  const Attention* attentionFor(uint32_t rid) const;
  const Attention* attentionForSession(uint32_t sid) const;

  size_t sessionCount() const { return nSessions; }
  const Session& session(size_t i) const { return sessions[i]; }
  size_t attentionCount() const { return nAttentions; }
  const Attention& attention(size_t i) const { return attentions[i]; }
  bool attentionOverflow() const { return overflow; }
  void setAttentionOverflow(bool v) { overflow = v; }
  // Count of requests waiting: held ones plus any that did not fit.
  size_t waitingCount() const { return nAttentions; }

  // Session indexes in display order (rank, then most recent change). Returns the count.
  size_t ordered(uint8_t* out, size_t cap) const;

  // Hash of what the screens can show: sessions in display order (not tool, tst, sub or ctx) and
  // the requests (not their arrival or expiry times).
  uint32_t shownHash() const;

 private:
  Session sessions[MAX_SESSIONS];
  bool seen[MAX_SESSIONS] = {};
  size_t nSessions = 0;
  Attention attentions[MAX_ATTENTIONS];
  size_t nAttentions = 0;
  bool overflow = false;
};

}  // namespace agentlink
