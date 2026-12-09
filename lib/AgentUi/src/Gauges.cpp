#include "AgentUi/Gauges.h"

#include <AgentLink/Repaint.h>

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

namespace ag = agentglyph;

int lineH(const Font f) { return LINE_H[static_cast<int>(f)]; }

constexpr uint32_t DAY_S = 86400;
constexpr int WINDOW_H = 45 + BAR_BOX_H + 30;  // the figure, the bar, the marks

void copy(char* dst, const size_t cap, const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  agentlink::copyText(dst, cap, src, strlen(src));
}

void fillWindow(GaugeWindow& w, const UsageRow& r, const DeckInputs& in) {
  w = GaugeWindow{};
  w.row = r;
  if (r.state != DockState::Resets && r.state != DockState::RunsOut) return;
  snprintf(w.figure, sizeof(w.figure), "%u%%", static_cast<unsigned>(r.pct));
  if (r.resetAt) {
    formatTimeLeft(w.toReset, sizeof(w.toReset), r.toReset);
    if (r.toReset < DAY_S) formatClock(w.resetClock, sizeof(w.resetClock), r.resetAt, in.tzOffsetMin);
  }
  if (r.state == DockState::RunsOut) {
    formatTimeLeft(w.toRunOut, sizeof(w.toRunOut), r.toRunOut);
    if (r.toRunOut < DAY_S) formatClock(w.runOutClock, sizeof(w.runOutClock), r.runOutAt, in.tzOffsetMin);
  }
}

}  // namespace

void buildGaugesView(const agentlink::Model* model, const DeckInputs& in, GaugesView& out) {
  out.battery = in.battery;
  out.windowLabel[0] = in.windowLabel[0];
  out.windowLabel[1] = in.windowLabel[1];
  if (!model || !in.linked) {
    out.link = out.agentCount > 0 || out.windows[0].row.state != DockState::None ? DeckLink::Lost : DeckLink::Never;
    for (GaugeWindow& w : out.windows) {
      if (w.row.state != DockState::None) {
        w = GaugeWindow{};
        w.row.state = DockState::Unknown;
      }
    }
    return;
  }
  memset(static_cast<void*>(&out), 0, sizeof(out));
  out.battery = in.battery;
  out.windowLabel[0] = in.windowLabel[0];
  out.windowLabel[1] = in.windowLabel[1];
  out.link = DeckLink::Live;
  copy(out.host, sizeof(out.host), in.host);
  for (int w = 0; w < 2; ++w) {
    const UsageRow r =
        in.usage ? usageRow(*in.usage, w == 0 ? UsageWindow::FiveHour : UsageWindow::Week, in.nowUnix) : UsageRow{};
    fillWindow(out.windows[w], r, in);
  }
  // Agents with a known context figure, fullest first (insertion sort; at most MAX_SESSIONS).
  for (size_t i = 0; i < model->sessionCount(); ++i) {
    const agentlink::Session& s = model->session(i);
    if (s.state == AL_SESS_STATE_ENDED || s.ctx == agentlink::CTX_UNKNOWN) continue;
    GaugeAgent a;
    copy(a.name, sizeof(a.name), s.repo[0] ? s.repo : "?");
    copy(a.model, sizeof(a.model), s.mdl);
    a.ctx = s.ctx > 100 ? 100 : s.ctx;
    int j = out.agentCount;
    for (; j > 0 && out.agents[j - 1].ctx < a.ctx; --j) out.agents[j] = out.agents[j - 1];
    out.agents[j] = a;
    ++out.agentCount;
  }
}

void layoutGauges(const Box& area, const GaugesView& view, GaugesLayout& out) {
  out = GaugesLayout{};
  layoutRail(area, 0, out.rail);
  Box rest = area;
  rest.cutTop(RAIL_H);
  out.body = rest;
  rest.cutTop(16);
  for (Box& w : out.windows) {
    w = rest.cutTop(WINDOW_H);
    rest.cutTop(16);
  }
  out.rule = rest.cutTop(W_HAIR);
  rest.cutTop(GAP);
  int n = 0;
  for (int i = 0; i < view.agentCount && rest.h >= GAUGE_AGENT_H; ++i) out.agents[n++] = rest.cutTop(GAUGE_AGENT_H);
  out.agentCount = static_cast<uint8_t>(n);
}

namespace {

void drawWindow(Canvas& c, const Box& box, const GaugeWindow& w, const char* label) {
  Box b = box.inset(PAD, 0);
  Box head = b.cutTop(45);
  if (label) c.text(Font::Label, head.x, head.y + (head.h - lineH(Font::Label)) / 2, label, strlen(label));
  const bool shown = w.row.state == DockState::Resets || w.row.state == DockState::RunsOut;
  if (shown && w.figure[0]) {
    const int fw = c.textWidth(Font::Title, w.figure, strlen(w.figure));
    c.text(Font::Title, head.right() - fw, head.y, w.figure, strlen(w.figure));
  }
  const Box bar = b.cutTop(BAR_BOX_H);
  const int bw = bar.w < GAUGE_BAR_W ? bar.w : GAUGE_BAR_W;
  BarSpec spec;
  if (shown) {
    spec.fill = w.row.fill;
    spec.pace = w.row.pace;
    if (w.row.state == DockState::RunsOut) spec.tail = 1000;
  }
  if (w.row.state != DockState::None) drawBar(c, Box{bar.x + (bar.w - bw) / 2, bar.y, bw, BAR_BOX_H}, spec);
  if (!shown) return;
  Box marks = b.cutTop(30);
  const auto chip = [&](const ag::Glyph* g, const char* text) {
    if (!text || !*text) return;
    const int cw = chipWidth(c, g, text, Font::Label);
    if (cw > marks.w) return;
    drawChip(c, marks.cutLeft(cw), g, text, Font::Label);
    marks.cutLeft(20);
  };
  if (w.row.state == DockState::RunsOut) {
    chip(&ag::warn20, w.toRunOut);
    chip(&ag::clock20, w.runOutClock);
  }
  chip(&ag::rerun20, w.toReset);
  chip(&ag::clock20, w.resetClock);
}

}  // namespace

void drawGauges(Canvas& c, const GaugesLayout& l, const GaugesView& v) {
  RailView rail;
  rail.titleGlyph = v.link == DeckLink::Live ? nullptr : &ag::monitor_off28;
  rail.title = v.host[0] ? v.host : nullptr;
  rail.titleFont = Font::Label;
  rail.battery = v.battery;
  drawRail(c, l.rail, rail);
  for (int w = 0; w < 2; ++w) drawWindow(c, l.windows[w], v.windows[w], v.windowLabel[w]);
  c.fill(Box{l.rule.x + PAD, l.rule.y, l.rule.w - 2 * PAD, l.rule.h});
  for (int i = 0; i < l.agentCount; ++i) {
    const GaugeAgent& a = v.agents[i];
    Box row = l.agents[i].inset(PAD, 0);
    char fig[6];
    snprintf(fig, sizeof(fig), "%u%%", static_cast<unsigned>(a.ctx));
    const int fw = c.textWidth(Font::Label, "100%", 4);
    const Box fb = row.cutRight(fw);
    const int tw = c.textWidth(Font::Label, fig, strlen(fig));
    c.text(Font::Label, fb.right() - tw, fb.y + (fb.h - lineH(Font::Label)) / 2, fig, strlen(fig));
    row.cutRight(GAP);
    const Box bar = row.cutRight(GAUGE_AGENT_BAR_W);
    const Box track{bar.x, bar.y + (bar.h - 10) / 2, bar.w, 10};
    c.frame(track, W_HAIR);
    const Box inner = track.inset(W_HAIR);
    const int fill = inner.w * a.ctx / 100;
    if (fill > 0) c.fill(Box{inner.x, inner.y, fill, inner.h});
    row.cutRight(PAD);
    const Box name = row.cutLeft(row.w * 3 / 5);
    char buf[40];
    size_t n = fitText(c, Font::LabelBold, a.name, strlen(a.name), name.w, Cut::Middle, buf, sizeof(buf));
    if (n) c.text(Font::LabelBold, name.x, name.y + (name.h - lineH(Font::LabelBold)) / 2, buf, n);
    row.cutLeft(GAP);
    n = fitText(c, Font::Tiny, a.model, strlen(a.model), row.w, Cut::End, buf, sizeof(buf));
    if (n) c.text(Font::Tiny, row.x, row.y + (row.h - lineH(Font::Tiny)) / 2, buf, n);
  }
  if (v.link == DeckLink::Lost) drawHatch(c, l.body.inset(W_HAIR));
}

uint32_t urgentHash(const GaugesView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.link));
  return h.value();
}

uint32_t allHash(const GaugesView& v) {
  agentlink::Fnv h;
  h.add(&v, sizeof(v));
  return h.value();
}

}  // namespace agentui
