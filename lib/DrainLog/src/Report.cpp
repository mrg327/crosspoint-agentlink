#include "DrainLog/Report.h"

namespace drainlog {

agentlink::PowerReport toReport(const SpanRecord& r, const bool backfill) {
  const auto pct = [](const uint8_t v) -> uint32_t { return v == PCT_UNKNOWN ? 0 : v; };
  agentlink::PowerReport p;
  p.mv = r.mv;
  p.mvf = r.mv;
  p.vin = 0;
  p.chg = (r.flags & F_CHG) != 0;
  p.usb = (r.flags & F_USB) != 0;
  p.pct = pct(r.pct);
  p.on = r.ms[T_AWAKE];
  p.dim = 0;
  p.off = 0;
  p.deep = r.deep;
  p.lk = r.ms[T_LINKED];
  p.ble = r.ms[T_BLE];
  p.itvl = static_cast<uint32_t>(r.itvl) * 1250u;
  p.seq = r.seq;
  p.nd = (r.flags & F_DEEP) ? 1 : 0;
  p.hi = r.ms[T_HI];
  p.pnl = r.ms[T_PANEL];
  p.lt = r.ms[T_LIGHT];
  p.ltp = r.ltp;
  p.drf = r.drf;
  p.tch = r.tch;
  p.rd = r.ms[T_READER];
  p.ag = r.ms[T_AGENT];
  p.radio = r.ms[T_RADIO];
  p.t = r.t;
  p.boot = r.boot;
  p.rst = r.rst;
  p.bf = backfill;
  p.mv0 = r.mv0;
  p.pct0 = pct(r.pct0);
  return p;
}

}  // namespace drainlog
