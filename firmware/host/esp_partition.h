#pragma once
// Fausse mémoire : la partition 0 est le programme qui tourne (une image inventée), la 1 reçoit le nouveau.
#include "Arduino.h"
#define ESP_OK 0
struct esp_partition_t{uint32_t address,size;};
inline const esp_partition_t PART[2]={{0x10000,0x1E0000},{0x1F0000,0x1E0000}};
inline uint8_t*flash1=nullptr; inline int demarrage=0,ecritures=0,malEcrit=0,abimeUn=0; inline uint32_t TAILLE0=60000;
// image inventée : 0xE9, taille en 4..7, la marque et la version à 1000, puis une suite, et une somme à la fin
uint8_t octetImage(uint32_t i,uint32_t n,int v,int graine);
inline uint32_t sommeImage(uint32_t n,int v,int g){uint32_t s=7;for(uint32_t i=0;i<n-4;i++)s=s*31+octetImage(i,n,v,g);return s;}
int versionIci();
inline uint8_t lis1(int p,uint32_t i){if(p)return flash1?flash1[i]:0xFF;static uint32_t s=0;if(!s)s=sommeImage(TAILLE0,versionIci(),1);if(i>=TAILLE0)return 0xFF;return i<TAILLE0-4?octetImage(i,TAILLE0,versionIci(),1):s>>8*(i-TAILLE0+4);}
inline int esp_partition_erase_range(const esp_partition_t*p,uint32_t de,uint32_t n){if(p!=&PART[1]||de%4096||n%4096||de+n>p->size)return 1;if(!flash1){flash1=(uint8_t*)malloc(p->size);memset(flash1,0,p->size);}memset(flash1+de,0xFF,n);return 0;}
inline int esp_partition_write(const esp_partition_t*p,uint32_t de,const void*d,uint32_t n){if(p!=&PART[1]||!flash1||de+n>p->size)return 1;const uint8_t*b=(const uint8_t*)d;ecritures++;for(uint32_t i=0;i<n;i++){if(flash1[de+i]!=0xFF)malEcrit++;flash1[de+i]&=b[i];}if(abimeUn&&de>5000){flash1[de]^=1;abimeUn--;}return 0;}
inline int esp_partition_read(const esp_partition_t*p,uint32_t de,void*d,uint32_t n){for(uint32_t i=0;i<n;i++)((uint8_t*)d)[i]=lis1(p-PART,de+i);return 0;}
inline int esp_image_bonne(int p,uint32_t*len){if(lis1(p,0)!=0xE9)return 1;uint32_t n=0;for(int i=0;i<4;i++)n|=(uint32_t)lis1(p,4+i)<<8*i;if(n<2000||n>PART[p].size)return 1;uint32_t s=7,q=0;for(uint32_t i=0;i<n-4;i++)s=s*31+lis1(p,i);for(int i=0;i<4;i++)q|=(uint32_t)lis1(p,n-4+i)<<8*i;if(s!=q)return 1;*len=n;return 0;}
inline const esp_partition_t*esp_ota_get_next_update_partition(const void*){return &PART[1];} inline const esp_partition_t*esp_ota_get_running_partition(){return &PART[0];}
inline int esp_ota_set_boot_partition(const esp_partition_t*p){uint32_t n;int i=p-PART;if(esp_image_bonne(i,&n))return 1;demarrage=i;return 0;} inline int esp_ota_mark_app_valid_cancel_rollback(){return 0;}
