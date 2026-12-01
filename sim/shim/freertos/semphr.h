#pragma once
#include "FreeRTOS.h"
SemaphoreHandle_t xSemaphoreCreateMutex();
int xSemaphoreTake(SemaphoreHandle_t m, TickType_t);
int xSemaphoreGive(SemaphoreHandle_t m);
