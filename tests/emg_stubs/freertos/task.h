#pragma once
#include "FreeRTOS.h"
using TaskHandle_t = void*;
BaseType_t xTaskCreatePinnedToCore(void (*)(void*),const char*,unsigned,void*,int,TaskHandle_t*,int);
unsigned ulTaskNotifyTake(BaseType_t,TickType_t);
void xTaskNotifyGive(TaskHandle_t);
void vTaskNotifyGiveFromISR(TaskHandle_t,BaseType_t*);
void vTaskDelay(TickType_t);
void vTaskDelete(TaskHandle_t);
void vTaskSuspend(TaskHandle_t);
