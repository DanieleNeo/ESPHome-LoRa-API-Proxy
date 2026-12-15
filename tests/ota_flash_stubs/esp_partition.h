#pragma once
#include <cstdint>
#include <cstddef>
enum { ESP_PARTITION_TYPE_APP=0, ESP_PARTITION_TYPE_DATA=1, ESP_PARTITION_SUBTYPE_APP_OTA_0=16 };
struct esp_partition_t{uint32_t address,size;int type,subtype;bool encrypted;};
int esp_partition_erase_range(const esp_partition_t*,size_t,size_t);
int esp_partition_write(const esp_partition_t*,size_t,const void*,size_t);
int esp_partition_read(const esp_partition_t*,size_t,void*,size_t);
using esp_partition_subtype_t=int;
const esp_partition_t *esp_partition_find_first(int,esp_partition_subtype_t,const char*);
