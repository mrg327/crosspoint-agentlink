#pragma once

#include <AgentLink/Link.h>

#include "DrainLog/Span.h"

namespace drainlog {

// The power message (core ext/power.cddl, type 27) for a stored span. An e-ink screen is in use the
// whole time the reader is awake, so `on` is the awake time and `dim` and `off` are 0; `mvf` is `mv`
// (no filtered reading) and `vin` 0 (not measured). An unknown percent goes out as 0 beside mv 0.
agentlink::PowerReport toReport(const SpanRecord& r, bool backfill);

}  // namespace drainlog
