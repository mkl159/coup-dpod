#pragma once
#include "esp_partition.h"
#define UPDATE_SIZE_UNKNOWN 0
struct UpdateT{uint32_t n=0;bool on=false;bool isRunning(){return on;}void abort(){on=false;}bool begin(int){on=true;n=0;esp_partition_erase_range(&PART[1],0,PART[1].size);return true;}
size_t write(uint8_t*b,size_t k){if(n+k>PART[1].size)return 0;esp_partition_write(&PART[1],n,b,k);n+=k;return k;}bool end(bool){on=false;return esp_ota_set_boot_partition(&PART[1])==0;}bool hasError(){return false;}};inline UpdateT Update;
