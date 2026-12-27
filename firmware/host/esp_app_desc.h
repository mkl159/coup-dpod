#pragma once
inline int esp_app_get_elf_sha256(char*d,size_t n){strncpy(d,"51a0cafe",n);d[n-1]=0;return n;}
