#pragma once
#define WIFI_SECOND_CHAN_NONE 0
inline void esp_wifi_set_channel(int,int){}
struct wifi_sta_list_t{struct{int8_t rssi;}sta[10];int num;};inline int esp_wifi_ap_get_sta_list(wifi_sta_list_t*l){l->num=1;l->sta[0].rssi=-47;return 0;}
