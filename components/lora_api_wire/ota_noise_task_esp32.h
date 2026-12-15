#pragma once
#include "esphome/core/defines.h"
#ifdef USE_LAP_OTA_GATEWAY
#include "ota_noise_task.h"
#include "ota_noise_esp32.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
namespace esphome::lora_api_wire::ota {
struct Esp32NoiseTaskPlatform {
 static uint32_t now(){return uint32_t(esp_timer_get_time()/1000);}
 static bool memory_ok(size_t min){return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>=min;}
 static bool spawn(void (*fn)(void*),void *arg){return xTaskCreate(fn,"lap_ota_noise",16384,arg,tskIDLE_PRIORITY+1,nullptr)==pdPASS;}
 static void yield(){vTaskDelay(1);}
 static void exit(){vTaskDelete(nullptr);}
};
class Esp32NoiseUploadTask final:public NoiseUploadTask<Esp32NoiseUploadServer,Esp32NoiseTaskPlatform>{
 public:using NoiseUploadTask<Esp32NoiseUploadServer,Esp32NoiseTaskPlatform>::NoiseUploadTask;
};
}

#endif  // USE_LAP_OTA_GATEWAY
