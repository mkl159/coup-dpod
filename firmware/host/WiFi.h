#pragma once
#define WIFI_AP 2
#define WIFI_STA 1
typedef int wifi_power_t;
#define WIFI_POWER_8_5dBm 34
#define WIFI_POWER_13dBm 52
#define WIFI_POWER_17dBm 68
extern int telephones;
struct WF{struct{bool started(){return true;}}STA;void mode(int){}void softAP(const char*,const char*,int,int=0,int=4){}int softAPIP(){return 0;}int softAPgetStationNum(){return telephones;}void softAPmacAddress(uint8_t*m){memset(m,0,6);m[0]=2;m[5]=js_id();}void setSleep(bool){}void setTxPower(int p){js_power(p);}};extern WF WiFi;
