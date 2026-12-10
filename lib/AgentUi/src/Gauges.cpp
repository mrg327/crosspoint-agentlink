#include "AgentUi/Gauges.h"

#include <AgentLink/Repaint.h>

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"

namespace agentui {

namespace {

namespace ag = agentglyph;
using v2::Glyph;

void copy(char* dst, const size_t cap, const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  agentlink::copyText(dst, cap, src, strlen(src));
}

bool shown(const UsageRow& r) { return r.state == DockState::Resets || r.state == DockState::RunsOut; }

void fillWindow(GaugeWindow& w, const UsageRow& r) {
  w = GaugeWindow{};
  w.row = r;
  if (!shown(r)) return;
  snprintf(w.figure, sizeof(w.figure), "%u%%", static_cast<unsigned>(r.pct > 100 ? 100 : r.pct));
  if (r.state == DockState::RunsOut) {
    formatTimeLeft(w.tag, sizeof(w.tag), r.toRunOut);
  } else if (r.resetAt) {
    formatTimeLeft(w.tag, sizeof(w.tag), r.toReset);
  }
}

}  // namespace

void buildGaugesView(const agentlink::Model* model, const DeckInputs& in, GaugesView& out) {
  if (!model || !in.linked) {
    // The last values stay under the lost band (REFINE.md 6.4).
    const bool had = out.agentCount > 0 || out.windows[0].row.state != DockState::None ||
                     out.windows[1].row.state != DockState::None;
    if (!had) memset(static_cast<void*>(&out), 0, sizeof(out));
    out.link = had ? DeckLink::Lost : DeckLink::Never;
    out.battery = in.battery;
    out.windowLabel[0] = in.windowLabel[0];
    out.windowLabel[1] = in.windowLabel[1];
    return;
  }
  memset(static_cast<void*>(&out), 0, sizeof(out));
  out.battery = in.battery;
  out.windowLabel[0] = in.windowLabel[0];
  out.windowLabel[1] = in.windowLabel[1];
  out.link = DeckLink::Live;
  for (int w = 0; w < 2; ++w) {
    const UsageRow r =
        in.usage ? usageRow(*in.usage, w == 0 ? UsageWindow::FiveHour : UsageWindow::Week, in.nowUnix) : UsageRow{};
    fillWindow(out.windows[w], r);
  }
  // Agents with a known context figure, fullest first (insertion sort; at most MAX_SESSIONS).
  for (size_t i = 0; i < model->sessionCount(); ++i) {
    const agentlink::Session& s = model->session(i);
    if (s.state == AL_SESS_STATE_ENDED || s.ctx == agentlink::CTX_UNKNOWN) continue;
    GaugeAgent a;
    copy(a.name, sizeof(a.name), s.repo[0] ? s.repo : "?");
    a.ctx = s.ctx > 100 ? 100 : s.ctx;
    int j = out.agentCount;
    for (; j > 0 && out.agents[j - 1].ctx < a.ctx; --j) out.agents[j] = out.agents[j - 1];
    out.agents[j] = a;
    ++out.agentCount;
  }
}

void layoutGauges(const Box& area, const GaugesView& view, GaugesLayout& out) {
  using namespace v2;
  out = GaugesLayout{};
  const Box col = column(area);
  const int top = area.y;
  HeadSpec head;
  layoutHead(area, head, out.head);
  out.band = lostBand(out.head);
  for (int w = 0; w < 2; ++w) {
    const int y = top + GAUGES_WINDOW_Y[w];
    out.labels[w] = Box{col.x, y, INDENT_GLYPH - GAP_ZONE, GAUGE_H};
    layoutGauge(Box{col.x + INDENT_GLYPH, y, col.w - INDENT_GLYPH, GAUGE_H}, out.gauges[w]);
    out.tags[w] = Box{col.x + INDENT_GLYPH, y + GAUGE_H, col.w - INDENT_GLYPH, PITCH_FINE};
  }
  out.rule = ruleAt(area, top + GAUGES_RULE_Y);
  Box rest{col.x, top + GAUGES_AGENTS_Y, col.w, area.bottom() - (top + GAUGES_AGENTS_Y)};
  int n = 0;
  for (int i = 0; i < view.agentCount && rest.h >= ROW1_H; ++i) out.agents[n++] = rest.cutTop(ROW1_H);
  out.agentCount = static_cast<uint8_t>(n);
}

void layoutGaugesAgent(const Box& row, Box& name, v2::GaugeLayout& gauge) {
  using namespace v2;
  name = Box{row.x, row.y, GAUGES_NAME_W, row.h};
  layoutGauge(Box{row.x + INDENT_COVER, row.y + (row.h - GAUGE_H) / 2, row.w - INDENT_COVER, GAUGE_H}, gauge);
}

void drawGauges(Canvas& c, const GaugesLayout& l, const GaugesView& v) {
  v2::HeadView head;
  head.back = &ag::back24;
  head.glyph = &ag::gauges24;
  head.battery = v.battery;
  v2::drawHead(c, l.head, head);
  if (v.link == DeckLink::Lost) v2::drawLostBand(c, l.band);
  for (int w = 0; w < 2; ++w) {
    const GaugeWindow& win = v.windows[w];
    v2::textLeft(c, Font::Label, l.labels[w], v.windowLabel[w]);
    v2::GaugeView gv;
    if (shown(win.row)) {
      gv.fill = win.row.fill;
      gv.pace = win.row.pace;
      if (win.row.state == DockState::RunsOut) gv.tail = 1000;
      gv.figure = win.figure;
    }
    v2::drawGauge(c, l.gauges[w], gv);
    if (shown(win.row) && win.tag[0]) {
      const Glyph& g = win.row.state == DockState::RunsOut ? ag::warn24 : ag::clock24;
      const Box& t = l.tags[w];
      c.glyph(g, t.x, t.y + (t.h - g.size) / 2);
      v2::textLeft(c, Font::Fine, Box{t.x + g.size + v2::GAP, t.y, t.w - g.size - v2::GAP, t.h}, win.tag);
    }
  }
  v2::drawRule(c, l.rule);
  for (int i = 0; i < l.agentCount; ++i) {
    const GaugeAgent& a = v.agents[i];
    Box name;
    v2::GaugeLayout g;
    layoutGaugesAgent(l.agents[i], name, g);
    v2::textLeft(c, Font::LabelBold, name, a.name);
    char fig[6] = "";
    if (a.ctx > 0) snprintf(fig, sizeof(fig), "%u%%", static_cast<unsigned>(a.ctx));
    v2::GaugeView gv;
    gv.fill = static_cast<int16_t>(a.ctx * 10);
    gv.figure = fig;
    v2::drawGauge(c, g, gv);
  }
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
