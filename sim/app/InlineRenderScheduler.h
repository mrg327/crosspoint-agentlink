#pragma once

#include "activities/ActivityManager.h"

namespace sim::app {

// The sim's RenderScheduler (sim/app/SimActivityRoutes.cpp).
class InlineRenderScheduler final : public RenderScheduler {
 public:
  void begin(ActivityManager& activityManager) override { manager = &activityManager; }
  void request() override;
  void requestAndWait(SemaphoreHandle_t) override { request(); }

 private:
  ActivityManager* manager = nullptr;
  bool rendering = false;
};

}  // namespace sim::app
