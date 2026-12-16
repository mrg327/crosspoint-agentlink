#include "AgentLink/Model.h"

#include <cstring>

#include "AgentLink/Repaint.h"

namespace agentlink {

Step stepOf(const char* tool) {
  if (!tool || !tool[0]) return Step::None;
  const auto is = [tool](const char* name) { return strcmp(tool, name) == 0; };
  if (is("Edit") || is("MultiEdit") || is("Write") || is("NotebookEdit")) return Step::Edit;
  if (is("Bash") || is("BashOutput") || is("KillShell")) return Step::Run;
  if (is("Read") || is("NotebookRead")) return Step::Read;
  if (is("Grep") || is("Glob") || is("LS")) return Step::Search;
  if (is("WebFetch") || is("WebSearch")) return Step::Web;
  return Step::Other;
}

void pushStep(Session& s, const Step step, const uint32_t atUnix) {
  for (size_t i = MAX_STEPS - 1; i > 0; --i) {
    s.steps[i] = s.steps[i - 1];
    s.stepAt[i] = s.stepAt[i - 1];
  }
  s.steps[0] = step;
  s.stepAt[0] = atUnix;
}

bool copyText(char* dst, const size_t cap, const char* src, size_t len) {
  if (cap == 0) return false;
  bool whole = true;
  if (len > cap - 1) {
    len = cap - 1;
    // Back up over continuation bytes so the cut lands on a character start.
    while (len > 0 && (static_cast<uint8_t>(src[len]) & 0xC0) == 0x80) --len;
    whole = false;
  }
  memcpy(dst, src, len);
  dst[len] = '\0';
  return whole;
}

int sessionRank(const Session& s) {
  switch (s.state) {
    case AL_SESS_STATE_INPUT:
      return 5;
    case AL_SESS_STATE_ERROR:
      return 4;
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      return 3;
    case AL_SESS_STATE_DONE:
      return 2;
    case AL_SESS_STATE_IDLE:
      return 1;
    default:
      return 0;  // ended
  }
}

void Model::clear() {
  nSessions = 0;
  nAttentions = 0;
  overflow = false;
}

void Model::beginSnapshot() {
  for (size_t i = 0; i < nSessions; ++i) seen[i] = false;
}

void Model::markSeen(const Session* s) {
  if (s < sessions || s >= sessions + nSessions) return;
  seen[s - sessions] = true;
}

void Model::endSnapshot() {
  size_t w = 0;
  for (size_t i = 0; i < nSessions; ++i) {
    if (!seen[i]) continue;
    if (w != i) sessions[w] = sessions[i];
    seen[w] = true;
    ++w;
  }
  nSessions = w;
}

const Session* Model::find(const uint32_t sid) const {
  for (size_t i = 0; i < nSessions; ++i) {
    if (sessions[i].sid == sid) return &sessions[i];
  }
  return nullptr;
}

Session* Model::sessionFor(const uint32_t sid, const bool create, const int rankHint) {
  for (size_t i = 0; i < nSessions; ++i) {
    if (sessions[i].sid == sid) return &sessions[i];
  }
  if (!create) return nullptr;
  size_t slot = nSessions;
  if (nSessions == MAX_SESSIONS) {
    // Full: displace the lowest-ranked, least recently changed session if the new one outranks it.
    size_t worst = 0;
    for (size_t i = 1; i < nSessions; ++i) {
      const int ri = sessionRank(sessions[i]);
      const int rw = sessionRank(sessions[worst]);
      if (ri < rw || (ri == rw && sessions[i].tst < sessions[worst].tst)) worst = i;
    }
    if (sessionRank(sessions[worst]) >= rankHint) return nullptr;
    slot = worst;
  } else {
    ++nSessions;
  }
  sessions[slot] = Session{};
  sessions[slot].sid = sid;
  seen[slot] = false;
  return &sessions[slot];
}

void Model::removeSession(const uint32_t sid) {
  for (size_t i = 0; i < nSessions; ++i) {
    if (sessions[i].sid != sid) continue;
    for (size_t k = i + 1; k < nSessions; ++k) {
      sessions[k - 1] = sessions[k];
      seen[k - 1] = seen[k];
    }
    --nSessions;
    return;
  }
}

Attention* Model::addAttention(const uint32_t rid) {
  for (size_t i = 0; i < nAttentions; ++i) {
    if (attentions[i].rid == rid) {
      attentions[i] = Attention{};
      attentions[i].rid = rid;
      return &attentions[i];
    }
  }
  if (nAttentions == MAX_ATTENTIONS) {
    overflow = true;
    return nullptr;
  }
  Attention& a = attentions[nAttentions++];
  a = Attention{};
  a.rid = rid;
  return &a;
}

void Model::clearAttention(const uint32_t rid) {
  for (size_t i = 0; i < nAttentions; ++i) {
    if (attentions[i].rid != rid) continue;
    for (size_t k = i + 1; k < nAttentions; ++k) attentions[k - 1] = attentions[k];
    --nAttentions;
    return;
  }
}

void Model::clearAttentions() {
  nAttentions = 0;
  overflow = false;
}

const Attention* Model::attentionFor(const uint32_t rid) const {
  for (size_t i = 0; i < nAttentions; ++i) {
    if (attentions[i].rid == rid) return &attentions[i];
  }
  return nullptr;
}

const Attention* Model::attentionForSession(const uint32_t sid) const {
  for (size_t i = 0; i < nAttentions; ++i) {
    if (attentions[i].sid == sid) return &attentions[i];
  }
  return nullptr;
}

size_t Model::ordered(uint8_t* out, const size_t cap) const {
  const size_t n = nSessions < cap ? nSessions : cap;
  for (size_t i = 0; i < n; ++i) out[i] = static_cast<uint8_t>(i);
  // Insertion sort: at most MAX_SESSIONS entries.
  const auto before = [this](const Session& a, const Session& b) {
    const bool aw = attentionForSession(a.sid) != nullptr;
    const bool bw = attentionForSession(b.sid) != nullptr;
    if (aw != bw) return aw;
    const int ra = sessionRank(a);
    const int rb = sessionRank(b);
    if (ra != rb) return ra > rb;
    return a.tst > b.tst;
  };
  for (size_t i = 1; i < n; ++i) {
    const uint8_t v = out[i];
    size_t j = i;
    while (j > 0 && before(sessions[v], sessions[out[j - 1]])) {
      out[j] = out[j - 1];
      --j;
    }
    out[j] = v;
  }
  return n;
}

uint32_t Model::shownHash() const {
  Fnv h;
  uint8_t order[MAX_SESSIONS];
  const size_t n = ordered(order, MAX_SESSIONS);
  h.add(static_cast<uint32_t>(n));
  for (size_t i = 0; i < n; ++i) {
    const Session& s = sessions[order[i]];
    h.add(s.sid);
    h.byte(s.agent);
    h.byte(s.state);
    h.add(s.repo);
    h.add(s.sum);
    h.add(s.q);
    h.add(s.hostName);
    h.add(s.lm);
    h.add(s.ll);
    h.add(s.lp);
    // Folio's figures (proto 0.30 reader): not ctx, n, ok or t0, which change on every tool call.
    h.add(s.br);
    h.add(s.mdl);
    h.add(s.qd);
    h.add(s.er);
    h.byte(static_cast<uint8_t>((s.failedTurn ? 1 : 0) | s.pcWhy << 1 | (s.answered ? 0x80 : 0)));
    const uint8_t marks[] = {s.pm,       s.prs,
                             s.rpCount,  static_cast<uint8_t>(s.ntf ? 1 : 0),
                             s.turn.has, static_cast<uint8_t>(s.turn.tp ? 1 : 0)};
    h.add(marks, sizeof(marks));
    for (uint8_t r = 0; r < s.rpCount && r < MAX_REPLIES; ++r) h.add(s.rp[r]);
    const uint32_t figures[] = {s.pr,      s.snz,     s.eta,     static_cast<uint32_t>(static_cast<int32_t>(s.exit)),
                                s.turn.fc, s.turn.la, s.turn.lr, s.turn.dur};
    for (const uint32_t f : figures) h.add(f);
  }
  h.add(static_cast<uint32_t>(nAttentions));
  h.byte(overflow ? 1 : 0);
  for (size_t i = 0; i < nAttentions; ++i) {
    const Attention& a = attentions[i];
    h.add(a.rid);
    h.add(a.sid);
    h.add(a.textLen);
    const uint8_t flags[] = {a.kind, a.acts, a.grantMask, a.optCount, a.questionCount, a.ruleScope};
    h.add(flags, sizeof(flags));
    h.byte(a.hasRule ? 1 : 0);
    h.byte(a.ruleWide ? 1 : 0);
    h.add(a.title);
    h.add(a.text);
    h.add(a.rule);
    h.byte(a.rv);
    h.add(a.rl);
    h.add(a.addN);
    h.add(a.delN);
    h.add(a.note);
    for (uint8_t o = 0; o < a.optCount && o < MAX_OPTS; ++o) h.add(a.opts[o]);
    for (uint8_t q = 0; q < a.questionCount && q < MAX_QUESTIONS; ++q) {
      const Question& qu = a.questions[q];
      h.add(qu.header);
      h.add(qu.text);
      h.byte(qu.multi ? 1 : 0);
      h.byte(qu.optCount);
      for (uint8_t o = 0; o < qu.optCount && o < MAX_QUESTION_OPTS; ++o) h.add(qu.opts[o]);
    }
  }
  return h.value();
}

}  // namespace agentlink
