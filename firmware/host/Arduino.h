#pragma once
// Fausse carte ESP32 pour le navigateur : le vrai pod.ino est compilé tel quel par-dessus.
#include <string>
#include <map>
#include <functional>
#include <deque>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <algorithm>
#include <type_traits>
#define IRAM_ATTR
#define RTC_DATA_ATTR
#define PROGMEM
#define PGM_P const char*
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define LOW 0
#define HIGH 1
#define RISING 1
#define IMP(n) __attribute__((import_module("env"),import_name(#n))) extern "C"
extern "C" {
__attribute__((import_module("env"),import_name("now"))) uint32_t js_now();
__attribute__((import_module("env"),import_name("rnd"))) uint32_t js_rnd();
__attribute__((import_module("env"),import_name("send"))) void js_send(const uint8_t*,const uint8_t*,int);
__attribute__((import_module("env"),import_name("led"))) void js_led(int,uint32_t);
__attribute__((import_module("env"),import_name("motor"))) void js_motor(int);
__attribute__((import_module("env"),import_name("web"))) void js_web(int,const char*,int);
__attribute__((import_module("env"),import_name("restart"))) void js_restart();
__attribute__((import_module("env"),import_name("sleep"))) void js_sleep();
__attribute__((import_module("env"),import_name("power"))) void js_power(int);
__attribute__((import_module("env"),import_name("mv"))) uint32_t js_mv();
__attribute__((import_module("env"),import_name("id"))) int js_id();
__attribute__((import_module("env"),import_name("put"))) void js_put(const char*,const void*,int);
__attribute__((import_module("env"),import_name("get"))) int js_get(const char*,void*,int);
}
using std::min; using std::max;
template<class A,class B,class C> long constrain(A v,B a,C b){return v<a?a:v>b?b:v;}
inline uint32_t millis(){return js_now();}
#include <ctime>
#include <sys/time.h>
inline int64_t decalHeure=0;   // heure donnée par le téléphone, moins le temps écoulé
#define settimeofday(v,z) (decalHeure=(int64_t)(v)->tv_sec-js_now()/1000)
#define time(x) (uint32_t)(decalHeure+js_now()/1000)
 inline void delay(int){}
inline long random(long n){return n>0?js_rnd()%n:0;} inline long random(long a,long b){return a+random(b-a);}
struct String:std::string{ using std::string::string; String(){} String(const std::string&s):std::string(s){}
 template<class V,class=typename std::enable_if<std::is_arithmetic<V>::value>::type> explicit String(V v):std::string(std::to_string(v)){}
 long toInt()const{return atol(c_str());}
 String& operator+=(const char*b){append(b);return *this;} String& operator+=(const String&b){append(b);return *this;} };
template<class V,class=typename std::enable_if<std::is_arithmetic<V>::value>::type> String operator+(const String&a,V b){return String((const std::string&)a+std::to_string(b));}
inline String operator+(const String&a,const char*b){return String((const std::string&)a+b);} inline String operator+(const String&a,const String&b){return String((const std::string&)a+(const std::string&)b);}
inline String operator+(const char*a,const String&b){return String(std::string(a)+(const std::string&)b);}
extern bool bootBtn; extern void (*tapIsr)(); extern int prise,railOn,fautes; extern bool deuxTapes,reveilCharge,viteTenu;extern int viteOn,reveilCause;extern uint32_t reveilMs;
extern int bleueOn; inline void pinMode(int p,int m){if(p==21)viteOn=m==1;if(p==8&&m!=1)bleueOn=0;} inline void digitalWrite(int p,int v){if(p==20)railOn=v;if(p==8)bleueOn=!v;} inline int digitalRead(int p){return p==9?!bootBtn:p==0?prise!=1:p==1?prise!=2:0;} inline void analogWrite(int,int v){js_motor(v);} inline uint32_t analogReadMilliVolts(int){return js_mv()/2;}
inline void attachInterrupt(int,void(*f)(),int){tapIsr=f;}
struct SerialT{void begin(int){} template<class...A> void printf(A...){} void println(const char*){}}; extern SerialT Serial;
inline float temperatureRead(){return 41.5f;}
struct ESPT{void restart(){js_restart();}const char*getChipModel(){return "ESP32-C3";}int getChipRevision(){return 4;}int getCpuFreqMHz(){return 160;}long getFlashChipSize(){return 4194304;}long getSketchSize(){return 1228800;}long getFreeSketchSpace(){return 1310720;}long getFreeHeap(){return 163840;}long getMinFreeHeap(){return 141312;}long getHeapSize(){return 284672;}uint64_t getEfuseMac(){return 2ull|(uint64_t)(js_id()&255)<<40|(uint64_t)0x5A<<24;}}; extern ESPT ESP;
struct Q{std::deque<std::string> d;size_t n;}; typedef Q* QueueHandle_t; inline Q* xQueueCreate(int,size_t n){return new Q{{},n};}
inline int xQueueSend(Q*q,void*p,int){if(q->d.size()>=32)return 0;q->d.push_back(std::string((char*)p,q->n));return 1;} inline int xQueueReceive(Q*q,void*p,int){if(q->d.empty())return 0;memcpy(p,q->d.front().data(),q->n);q->d.pop_front();return 1;}

enum esp_reset_reason_t{ESP_RST_UNKNOWN,ESP_RST_POWERON,ESP_RST_EXT,ESP_RST_SW,ESP_RST_PANIC,ESP_RST_INT_WDT,ESP_RST_TASK_WDT,ESP_RST_WDT,ESP_RST_DEEPSLEEP,ESP_RST_BROWNOUT};extern int raison;inline esp_reset_reason_t esp_reset_reason(){return (esp_reset_reason_t)raison;}
