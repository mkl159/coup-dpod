#pragma once
#include "esp_partition.h"
#define ESP_IMAGE_VERIFY_SILENT 1
struct esp_partition_pos_t{uint32_t offset,size;};struct esp_image_metadata_t{uint32_t image_len;};
inline int esp_image_verify(int,const esp_partition_pos_t*p,esp_image_metadata_t*m){return esp_image_bonne(p->offset==PART[1].address,&m->image_len);}
