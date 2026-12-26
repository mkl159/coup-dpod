#pragma once
#define ESP_OK 0
#define WIFI_IF_AP 1
#define WIFI_IF_STA 0
struct esp_now_peer_info_t{uint8_t peer_addr[6];int channel,ifidx;};struct wifi_pkt_rx_ctrl_t{signed rssi:8;};struct esp_now_recv_info_t{uint8_t*src_addr;uint8_t*des_addr;wifi_pkt_rx_ctrl_t*rx_ctrl;};
bool esp_now_is_peer_exist(const uint8_t*);int esp_now_add_peer(esp_now_peer_info_t*);int esp_now_del_peer(const uint8_t*);int esp_now_send(const uint8_t*,const uint8_t*,size_t);inline int esp_now_init(){return 0;}typedef void(*rxcb)(const esp_now_recv_info_t*,const uint8_t*,int);void esp_now_register_recv_cb(rxcb);
