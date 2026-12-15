#pragma once
#include "FreeRTOS.h"
int xTaskCreate(void (*)(void*),const char*,uint32_t,void*,unsigned,void*);void vTaskDelay(uint32_t);void vTaskDelete(void*);
