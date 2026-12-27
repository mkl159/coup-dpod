#pragma once
// Fausse carte ESP32 pour le navigateur : le vrai pod.ino est compilé tel quel par-dessus.
#include <string>
#include <map>
#include <functional>
#include <deque>
#include <cstring>
#include <cstddef>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <algorithm>
#include <type_traits>
#ifdef NATIF   // natif.cpp : le même programme, avec le vrai serveur web, sur l'ordinateur
#include <thread>
#include <mutex>
#include <chrono>
#include <strings.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#else
#define SIMU
#endif
#define IRAM_ATTR
#define RTC_DATA_ATTR
#define PROGMEM
#define PGM_P const char*
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define OUTPUT_OPEN_DRAIN 3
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
#ifdef NATIF
inline uint32_t millis(){return js_now();}
#else   // sur la vraie puce, l'horloge avance aussi au milieu d'un tour de programme : ici, un appel sur huit la fait avancer d'une milliseconde, sans jamais reculer
inline uint32_t millis(){static uint32_t t=0,h=2463534242u;static bool plus=false;const uint32_t n=js_now();if(n!=t){t=n;plus=false;}if(!plus){h^=h<<13;h^=h>>17;h^=h<<5;plus=!(h&7);}return t+plus;}
#endif
#include <ctime>
#include <sys/time.h>
inline int64_t decalHeure=0;   // heure donnée par le téléphone, moins le temps écoulé
#define settimeofday(v,z) (decalHeure=(int64_t)(v)->tv_sec-js_now()/1000)
#define time(x) (uint32_t)(decalHeure+js_now()/1000)
inline void delayMicroseconds(int){}
#ifdef NATIF
inline void delay(int ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
#else
inline void delay(int){}
#endif
// Tâches et clé : ici tout se passe dans l'ordre, une seule chose à la fois. La clé vérifie quand même qu'on ne la prend pas deux fois : sur la vraie puce, tout se bloquerait.
typedef void* TaskHandle_t; extern int doublons;
#define portMAX_DELAY 0
#ifdef NATIF
struct CleT{std::timed_mutex m;}; typedef CleT* SemaphoreHandle_t; void bloque();
inline SemaphoreHandle_t xSemaphoreCreateMutex(){return new CleT;} inline int xSemaphoreTake(SemaphoreHandle_t c,int){if(!c->m.try_lock_for(std::chrono::seconds(8)))bloque();return 1;} inline int xSemaphoreGive(SemaphoreHandle_t c){c->m.unlock();return 1;}
inline int xTaskCreate(void(*f)(void*),const char*,int,void*,int,TaskHandle_t*){std::thread(f,nullptr).detach();return 1;}
#else
struct CleT{int prise;}; typedef CleT* SemaphoreHandle_t;
inline SemaphoreHandle_t xSemaphoreCreateMutex(){return new CleT{0};} inline int xSemaphoreTake(SemaphoreHandle_t c,int){if(c->prise++)doublons++;return 1;} inline int xSemaphoreGive(SemaphoreHandle_t c){c->prise--;return 1;}
inline int xTaskCreate(void(*f)(void*),const char*,int,void*,int,TaskHandle_t*){f(nullptr);return 1;}
#endif
inline TaskHandle_t xTaskGetCurrentTaskHandle(){return nullptr;} inline void vTaskPrioritySet(TaskHandle_t,int){} inline int uxTaskGetStackHighWaterMark(TaskHandle_t){return 4000;} inline void enableLoopWDT(){} inline void feedLoopWDT(){}
inline long random(long n){return n>0?js_rnd()%n:0;} inline long random(long a,long b){return a+random(b-a);}
#ifdef NATIF   // la fausse puce compte les octets de tous les textes, pour voir s'ils sont rendus : voir getFreeHeap
#include <atomic>
inline std::atomic<long> prises{0};
template<class T> struct Compte{using value_type=T;Compte(){} template<class U> Compte(const Compte<U>&){} T*allocate(size_t n){prises+=n*sizeof(T);return std::allocator<T>().allocate(n);} void deallocate(T*p,size_t n){prises-=n*sizeof(T);std::allocator<T>().deallocate(p,n);}
 template<class U> bool operator==(const Compte<U>&)const{return true;} template<class U> bool operator!=(const Compte<U>&)const{return false;}};
using Texte=std::basic_string<char,std::char_traits<char>,Compte<char>>;
#else
using Texte=std::string;
#endif
struct String:Texte{ using Texte::basic_string; String(){} String(const Texte&s):Texte(s){}
 String(const String&)=default; String(String&&)=default; String& operator=(const String&)=default;
 String& operator=(String&&r){if(this!=&r){if(capacity()>=r.size()){assign(r.data(),r.size());String poubelle(std::move(r));}else Texte::operator=(std::move(r));}return *this;}   // comme la vraie bibliothèque : la place déjà prise est gardée
 template<class V,class=typename std::enable_if<std::is_arithmetic<V>::value>::type> explicit String(V v):Texte(std::to_string(v).c_str()){}
 long toInt()const{return atol(c_str());}
 int indexOf(char c,int de=0)const{size_t p=find(c,de);return p==npos?-1:(int)p;} int indexOf(const char*s,int de=0)const{size_t p=find(s,de);return p==npos?-1:(int)p;}
 String substring(int a)const{return a>=(int)size()?String():String(substr(a));} String substring(int a,int b)const{return a>=(int)size()||b<=a?String():String(substr(a,b-a));} bool startsWith(const char*s)const{return !compare(0,strlen(s),s);}
 void toLowerCase(){for(char&c:*this)c=tolower(c);} void remove(int a){erase(a);} void remove(int a,int n){erase(a,n);} void concat(const char*s,int n){append(s,n);}
 String& operator+=(char c){push_back(c);return *this;} String& operator+=(const char*b){append(b);return *this;} String& operator+=(const String&b){append(b);return *this;} };
template<class V,class=typename std::enable_if<std::is_arithmetic<V>::value>::type> String operator+(const String&a,V b){return String((const Texte&)a+std::to_string(b).c_str());}
inline String operator+(const String&a,const char*b){return String((const Texte&)a+b);} inline String operator+(const String&a,const String&b){return String((const Texte&)a+(const Texte&)b);}
inline String operator+(const char*a,const String&b){return String(Texte(a)+(const Texte&)b);}
extern bool bootBtn; extern void (*tapIsr)(); extern int prise,railOn,fautes; extern bool deuxTapes,reveilCharge,viteTenu;extern int viteOn,reveilCause;extern uint32_t reveilMs;
extern int bleueOn; inline void pinMode(int p,int m){if(p==21)viteOn=m==1;if(p==8&&m!=1)bleueOn=0;} inline void digitalWrite(int p,int v){if(p==20)railOn=v;if(p==8)bleueOn=!v;} inline int digitalRead(int p){return p==9?!bootBtn:p==0?prise!=1:p==1?prise!=2:0;} extern int moteurOn,ledMa,casse; inline void analogWrite(int,int v){moteurOn=v;js_motor(v);} inline uint32_t analogReadMilliVolts(int){const uint32_t v=js_mv();return v>2000?(v-(railOn&&!(casse&2)?ledMa/10:0)-(moteurOn&&!(casse&1)?6:0))/2:v/2;}   // la pile baisse un peu quand on tire dessus : 0,1 ohm
inline void attachInterrupt(int,void(*f)(),int){tapIsr=f;}
struct SerialT{void begin(int){} template<class...A> void printf(A...){} void println(const char*){}}; extern SerialT Serial;
inline float temperatureRead(){return 41.5f;}
struct ESPT{void restart(){js_restart();}const char*getChipModel(){return "ESP32-C3";}int getChipRevision(){return 4;}int getCpuFreqMHz(){return 160;}long getFlashChipSize(){return 4194304;}long getSketchSize(){return 1258291;}long getFreeSketchSpace(){return 1966080;}
#ifdef NATIF
long getFreeHeap(){const long l=142000-prises;if(l<creux)creux=l;return js_now()/37%5?l:std::min(l,30000L);} std::atomic<long> creux{142000}; long getMinFreeHeap(){return creux;}   // comme la vraie. Et un cinquième du temps, plus de place : les demandes doivent attendre, pas se perdre
#else
long getFreeHeap(){return 163840;}long getMinFreeHeap(){return 141312;}
#endif
long getHeapSize(){return 284672;}uint64_t getEfuseMac(){return 2ull|(uint64_t)(js_id()&255)<<40|(uint64_t)0x5A<<24;}}; extern ESPT ESP;
#ifdef NATIF
#define SEUL(q) std::lock_guard<std::mutex> garde(q->m)
struct Q{std::deque<std::string> d;size_t n;std::mutex m;};
#else
#define SEUL(q)
struct Q{std::deque<std::string> d;size_t n;};
#endif
typedef Q* QueueHandle_t; inline void vQueueDelete(Q*q){delete q;} inline Q* xQueueCreate(int,size_t n){Q*q=new Q;q->n=n;return q;}
inline int xQueueSend(Q*q,const void*p,int){SEUL(q);if(q->d.size()>=32)return 0;q->d.push_back(std::string((char*)p,q->n));return 1;} inline int xQueueReceive(Q*q,void*p,int){SEUL(q);if(q->d.empty())return 0;memcpy(p,q->d.front().data(),q->n);q->d.pop_front();return 1;}

enum esp_reset_reason_t{ESP_RST_UNKNOWN,ESP_RST_POWERON,ESP_RST_EXT,ESP_RST_SW,ESP_RST_PANIC,ESP_RST_INT_WDT,ESP_RST_TASK_WDT,ESP_RST_WDT,ESP_RST_DEEPSLEEP,ESP_RST_BROWNOUT,ESP_RST_SDIO,ESP_RST_USB,ESP_RST_JTAG,ESP_RST_EFUSE,ESP_RST_PWR_GLITCH,ESP_RST_CPU_LOCKUP};extern int raison;inline esp_reset_reason_t esp_reset_reason(){return (esp_reset_reason_t)raison;}
