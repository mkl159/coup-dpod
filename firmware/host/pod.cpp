#include "Arduino.h"
#include "WiFi.h"
#include "WebServer.h"
#include <set>
int telephones=0,bleueOn=0; int capteurOk=1,raison=1; SerialT Serial; ESPT ESP; WF WiFi; bool bootBtn=false; int prise=0,railOn=0,fautes=0,courantMax=0; bool deuxTapes=false,reveilCharge=false,viteTenu=false; int viteOn=0,reveilCause=0; uint32_t reveilMs=0; void (*tapIsr)()=nullptr;
void loop();
#include "pod_gen.h"
WireT Wire;
static rxcb cb; static std::set<std::string> peers; static uint8_t io[4096];
static std::string K(const uint8_t*m){return std::string((const char*)m,6);}
bool esp_now_is_peer_exist(const uint8_t*m){return peers.count(K(m));} int esp_now_add_peer(esp_now_peer_info_t*p){peers.insert(K(p->peer_addr));return 0;} int esp_now_del_peer(const uint8_t*m){peers.erase(K(m));return 0;}
void esp_now_register_recv_cb(rxcb c){cb=c;} int esp_now_send(const uint8_t*m,const uint8_t*d,size_t n){if(!peers.count(K(m)))return 1;js_send(m,d,n);return 0;}
#define EXP(n) extern "C" __attribute__((export_name(#n)))
EXP(buf) uint8_t* xbuf(){return io;}
EXP(demarre) void xsetup(){setup();}
EXP(boucle) void xloop(){loop();}
EXP(tape) void xtap(){if(tapIsr)tapIsr();}
EXP(capteur) void xcap(int v){capteurOk=v;}
EXP(cause) void xcause(int v){raison=v;}
EXP(boot) void xboot(int v){bootBtn=v;}
EXP(recoit) void xrx(int len,int rssi){wifi_pkt_rx_ctrl_t c{};c.rssi=rssi;esp_now_recv_info_t i{io,nullptr,&c};cb(&i,io+6,len);}
EXP(requete) int xweb(int len){io[len]=0;char*p=(char*)io,*e=p+len;std::string path=p;p+=path.size()+1;web.a.clear();while(p<e){std::string k=p;p+=k.size()+1;std::string v=p;p+=v.size()+1;web.a[k]=v;}auto f=web.h.find(path);if(f==web.h.end())return 404;f->second();return 200;}

EXP(rtc) uint8_t* xrtc(){return (uint8_t*)&meute;}
EXP(rtcn) int xrtcn(){return sizeof meute;}
EXP(reveil) void xreveil(int c){reveilCause=c;}
EXP(minuterie) int xmin(){return reveilMs;}
EXP(vite) int xvite(){return viteOn;}
EXP(tenu) int xtenu(){return viteTenu;}
EXP(prise) void xprise(int v){prise=v;}
EXP(etat) int xetat(){return railOn|(deuxTapes?2:0)|(reveilCharge?4:0)|fautes<<8;}
EXP(televerse) void xup(int octet){web.up.status=UPLOAD_FILE_START;web.charg();web.up.status=UPLOAD_FILE_WRITE;web.up.buf[0]=octet;web.up.currentSize=64;web.charg();web.up.status=UPLOAD_FILE_END;web.charg();}

EXP(courant) int xma(){int m=courantMax;courantMax=0;return m;}

EXP(telephones) void xtel(int n){telephones=n;}

EXP(bleue) int xbleue(){return bleueOn;}
