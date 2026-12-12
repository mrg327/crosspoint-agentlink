#pragma once
#include "FreeRTOS.h"
TickType_t xTaskGetTickCount();
TickType_t xTaskGetTickCountFromISR();
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t* prev, TickType_t inc);
BaseType_t xTaskDelayUntil(TickType_t* prev, TickType_t inc);
// Tasks are recorded, never started: the sim drives the work synchronously.
BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio,
                       TaskHandle_t* out);
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg,
                                   UBaseType_t prio, TaskHandle_t* out, BaseType_t core);
TaskHandle_t xTaskCreateStaticPinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg,
                                           UBaseType_t prio, StackType_t* st, StaticTask_t* tcb, BaseType_t core);
void vTaskDelete(TaskHandle_t t);
TaskHandle_t xTaskGetCurrentTaskHandle();
void vTaskSuspend(TaskHandle_t);
void vTaskResume(TaskHandle_t);
void vTaskPrioritySet(TaskHandle_t, UBaseType_t);
UBaseType_t uxTaskPriorityGet(TaskHandle_t);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t);
const char* pcTaskGetName(TaskHandle_t);
void taskYIELD();
// Notifications: counted so a "give then take" pair on one thread still works.
BaseType_t xTaskNotifyGive(TaskHandle_t t);
void vTaskNotifyGiveFromISR(TaskHandle_t t, BaseType_t* woken);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait);
enum eNotifyAction { eNoAction, eSetBits, eIncrement, eSetValueWithOverwrite, eSetValueWithoutOverwrite };
BaseType_t xTaskNotify(TaskHandle_t t, uint32_t v, eNotifyAction a);
BaseType_t xTaskNotifyWait(uint32_t, uint32_t, uint32_t* v, TickType_t);
BaseType_t xTaskNotifyFromISR(TaskHandle_t t, uint32_t v, eNotifyAction a, BaseType_t* woken);
