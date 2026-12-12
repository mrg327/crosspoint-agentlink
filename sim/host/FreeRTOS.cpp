// FreeRTOS on one thread. Mutexes always take; binary/counting semaphores and queues keep real
// counts so "give then take" on the same thread behaves; a take that would block returns at once
// (pdFALSE) rather than hang. Tasks are recorded and never run: the sim calls the firmware's work
// synchronously (sim/app).
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "SimHost.h"

namespace {

struct Sem {
  bool mutex;
  UBaseType_t count;
  UBaseType_t max;
};
struct Queue {
  UBaseType_t len, item;
  std::deque<std::vector<uint8_t>> items;
};
struct Task {
  std::string name;
  uint32_t notify = 0;
};

Task mainTask{"loopTask"};
std::map<void*, uint32_t>& notes() {
  static std::map<void*, uint32_t> n;
  return n;
}

}  // namespace

TickType_t xTaskGetTickCount() { return sim::nowMs(); }
TickType_t xTaskGetTickCountFromISR() { return sim::nowMs(); }
void vTaskDelay(TickType_t ticks) { sim::advanceMs(ticks); }
void vTaskDelayUntil(TickType_t* prev, TickType_t inc) {
  TickType_t target = *prev + inc;
  TickType_t now = sim::nowMs();
  if (static_cast<int32_t>(target - now) > 0) sim::advanceMs(target - now);
  *prev = target;
}
BaseType_t xTaskDelayUntil(TickType_t* prev, TickType_t inc) {
  vTaskDelayUntil(prev, inc);
  return pdTRUE;
}

static BaseType_t record(const char* name, TaskHandle_t* out) {
  auto* t = new Task{name ? name : "task"};
  if (out) *out = t;
  char line[96];
  snprintf(line, sizeof line, "sim: task '%s' not started (synchronous sim)", t->name.c_str());
  sim::logLine(line);
  return pdPASS;
}
BaseType_t xTaskCreate(TaskFunction_t, const char* name, uint32_t, void*, UBaseType_t, TaskHandle_t* out) {
  return record(name, out);
}
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t, const char* name, uint32_t, void*, UBaseType_t,
                                   TaskHandle_t* out, BaseType_t) {
  return record(name, out);
}
TaskHandle_t xTaskCreateStaticPinnedToCore(TaskFunction_t, const char* name, uint32_t, void*, UBaseType_t,
                                           StackType_t*, StaticTask_t*, BaseType_t) {
  TaskHandle_t h = nullptr;
  record(name, &h);
  return h;
}
void vTaskDelete(TaskHandle_t t) {
  if (t && t != &mainTask) delete static_cast<Task*>(t);
}
TaskHandle_t xTaskGetCurrentTaskHandle() { return &mainTask; }
void vTaskSuspend(TaskHandle_t) {}
void vTaskResume(TaskHandle_t) {}
void vTaskPrioritySet(TaskHandle_t, UBaseType_t) {}
UBaseType_t uxTaskPriorityGet(TaskHandle_t) { return 1; }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 4096; }
const char* pcTaskGetName(TaskHandle_t t) { return t ? static_cast<Task*>(t)->name.c_str() : mainTask.name.c_str(); }
void taskYIELD() {}

BaseType_t xTaskNotifyGive(TaskHandle_t t) {
  ++notes()[t];
  return pdPASS;
}
void vTaskNotifyGiveFromISR(TaskHandle_t t, BaseType_t* woken) {
  ++notes()[t];
  if (woken) *woken = pdFALSE;
}
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t) {
  uint32_t& n = notes()[&mainTask];
  uint32_t v = n;
  n = clear ? 0 : (n ? n - 1 : 0);
  return v;
}
BaseType_t xTaskNotify(TaskHandle_t t, uint32_t v, eNotifyAction a) {
  uint32_t& n = notes()[t];
  switch (a) {
    case eSetBits:
      n |= v;
      break;
    case eIncrement:
      ++n;
      break;
    case eSetValueWithOverwrite:
    case eSetValueWithoutOverwrite:
      n = v;
      break;
    default:
      break;
  }
  return pdPASS;
}
BaseType_t xTaskNotifyWait(uint32_t, uint32_t clearOnExit, uint32_t* v, TickType_t) {
  uint32_t& n = notes()[&mainTask];
  if (v) *v = n;
  bool had = n != 0;
  n &= ~clearOnExit;
  return had ? pdTRUE : pdFALSE;
}
BaseType_t xTaskNotifyFromISR(TaskHandle_t t, uint32_t v, eNotifyAction a, BaseType_t* woken) {
  if (woken) *woken = pdFALSE;
  return xTaskNotify(t, v, a);
}

static SemaphoreHandle_t mk(bool mutex, UBaseType_t max, UBaseType_t init) { return new Sem{mutex, init, max}; }
SemaphoreHandle_t xSemaphoreCreateMutex() { return mk(true, 1, 1); }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return mk(true, 1, 1); }
SemaphoreHandle_t xSemaphoreCreateBinary() { return mk(false, 1, 0); }
SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t max, UBaseType_t init) { return mk(false, max, init); }
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t*) { return xSemaphoreCreateMutex(); }
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t*) { return xSemaphoreCreateBinary(); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t) {
  auto* m = static_cast<Sem*>(s);
  if (!m) return pdFALSE;
  if (m->mutex) return pdTRUE;
  if (!m->count) return pdFALSE;
  --m->count;
  return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) {
  auto* m = static_cast<Sem*>(s);
  if (!m) return pdFALSE;
  if (m->mutex) return pdTRUE;
  if (m->count >= m->max) return pdFALSE;
  ++m->count;
  return pdTRUE;
}
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t s, TickType_t w) { return xSemaphoreTake(s, w); }
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t s) { return xSemaphoreGive(s); }
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t* woken) {
  if (woken) *woken = pdFALSE;
  return xSemaphoreGive(s);
}
BaseType_t xSemaphoreTakeFromISR(SemaphoreHandle_t s, BaseType_t* woken) {
  if (woken) *woken = pdFALSE;
  return xSemaphoreTake(s, 0);
}
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t) { return nullptr; }
UBaseType_t uxSemaphoreGetCount(SemaphoreHandle_t s) { return s ? static_cast<Sem*>(s)->count : 0; }
void vSemaphoreDelete(SemaphoreHandle_t s) { delete static_cast<Sem*>(s); }

QueueHandle_t xQueueCreate(UBaseType_t len, UBaseType_t item) { return new Queue{len, item, {}}; }
static BaseType_t put(QueueHandle_t q, const void* item, bool front, bool overwrite) {
  auto* Q = static_cast<Queue*>(q);
  if (!Q) return pdFALSE;
  if (overwrite) Q->items.clear();
  if (Q->items.size() >= Q->len) return errQUEUE_FULL;
  std::vector<uint8_t> v(static_cast<const uint8_t*>(item), static_cast<const uint8_t*>(item) + Q->item);
  if (front)
    Q->items.push_front(std::move(v));
  else
    Q->items.push_back(std::move(v));
  return pdPASS;
}
BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t) { return put(q, item, false, false); }
BaseType_t xQueueSendToBack(QueueHandle_t q, const void* item, TickType_t) { return put(q, item, false, false); }
BaseType_t xQueueSendToFront(QueueHandle_t q, const void* item, TickType_t) { return put(q, item, true, false); }
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void* item, BaseType_t* woken) {
  if (woken) *woken = pdFALSE;
  return put(q, item, false, false);
}
BaseType_t xQueueOverwrite(QueueHandle_t q, const void* item) { return put(q, item, false, true); }
BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t) {
  auto* Q = static_cast<Queue*>(q);
  if (!Q || Q->items.empty()) return pdFALSE;
  memcpy(item, Q->items.front().data(), Q->item);
  Q->items.pop_front();
  return pdTRUE;
}
BaseType_t xQueuePeek(QueueHandle_t q, void* item, TickType_t) {
  auto* Q = static_cast<Queue*>(q);
  if (!Q || Q->items.empty()) return pdFALSE;
  memcpy(item, Q->items.front().data(), Q->item);
  return pdTRUE;
}
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) { return q ? static_cast<Queue*>(q)->items.size() : 0; }
BaseType_t xQueueReset(QueueHandle_t q) {
  if (q) static_cast<Queue*>(q)->items.clear();
  return pdPASS;
}
void vQueueDelete(QueueHandle_t q) { delete static_cast<Queue*>(q); }
