#pragma once
// Fausse mémoire de plantage : « plantage » vaut 1 si le programme vient de planter, 2 si la trace vient d'un autre programme.
struct esp_core_dump_summary_t{char exc_task[16];uint32_t exc_pc;struct{uint8_t stackdump[1024];uint32_t dump_size;}exc_bt_info;uint8_t app_elf_sha256[10];struct{uint32_t mcause,ra;}ex_info;};
extern int plantage; inline int esp_core_dump_image_check(){return plantage?0:0x105;} inline int esp_core_dump_image_erase(){plantage=0;return 0;}
inline int esp_core_dump_get_summary(esp_core_dump_summary_t*s){memset(s,0,sizeof*s);strcpy(s->exc_task,"web");s->exc_pc=0x42012345;s->ex_info={5,0x42023456};memcpy(s->app_elf_sha256,plantage==2?"1a2b3c4d5":"51a0cafe5",9);const uint32_t w[6]={0x3fc90000,0x42034567,7,0x42045678,0x40381234,0x42056789};memcpy(s->exc_bt_info.stackdump,w,sizeof w);s->exc_bt_info.dump_size=sizeof w;return 0;}
