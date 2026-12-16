#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

class ActivityManager;

// Decides where ActivityManager::renderFrame() runs. On the device a FreeRTOS task
// (TaskRenderScheduler); in the host sim, inline on the caller's thread.
class RenderScheduler {
 public:
  virtual void begin(ActivityManager& manager) = 0;
  // Ask for one more frame; returns at once.
  virtual void request() = 0;
  // Ask for a frame and block until it is painted. Must not be called from the render
  // task or while holding renderingMutex.
  virtual void requestAndWait(SemaphoreHandle_t renderingMutex) = 0;

 protected:
  ~RenderScheduler() = default;
};

// The device's scheduler: one render task, woken by task notifications.
class TaskRenderScheduler final : public RenderScheduler {
 public:
  void begin(ActivityManager& manager) override;
  void request() override;
  void requestAndWait(SemaphoreHandle_t renderingMutex) override;

 private:
  static void trampoline(void* param);
  [[noreturn]] void loop();

  ActivityManager* manager = nullptr;
  TaskHandle_t renderTaskHandle = nullptr;
  // Set by requestAndWait(); read and cleared by the render task after the frame.
  // Only one waiting task is supported at a time.
  TaskHandle_t waitingTaskHandle = nullptr;
};
