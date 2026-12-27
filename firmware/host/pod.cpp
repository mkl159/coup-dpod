#include "Arduino.h"
#include "WiFi.h"
#include <set>
int telephones=0,bleueOn=0,doublons=0; int capteurOk=1,raison=1; SerialT Serial; ESPT ESP; WF WiFi; bool bootBtn=false; int prise=0,railOn=0,fautes=0,courantMax=0; bool deuxTapes=false,reveilCharge=false,viteTenu=false; int viteOn=0,reveilCause=0; uint32_t reveilMs=0; void (*tapIsr)()=nullptr; int moteurOn=0,ledMa=0,casse=0,plantage=0;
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
EXP(tape) void xtap(){if(tapIsr&&capteurOk&&(Wire.r2E==0x40||Wire.r2E==0x20)&&Wire.r2D==8){Wire.pic=4200;tapIsr();}}
static int sec=100;EXP(sec) void xsec(int v){sec=v;}   // un choc très sec : le capteur en sent plus que ce qu'on lui lit ensuite, en %
EXP(choc) void xchoc(int mg){Wire.pic=mg;if(mg*sec/50>=Wire.r1D*125&&tapIsr&&capteurOk&&Wire.r2E==0x40&&Wire.r2D==8)tapIsr();}   // un choc, en mg : il ne compte que s'il passe le seuil
EXP(seuil) int xseuil(){return Wire.r1D;}   // ce qu'il faut pour compter, en 62,5 mg
EXP(casse) void xcasse(int v){casse=v;}
EXP(plante) void xplante(int v){raison=v;plantage=v==3?2:1;}
EXP(bavard) int xbavard(){return bavard;}
EXP(capteur) void xcap(int v){capteurOk=v?1:0;if(v==2)Wire.r2E=Wire.r2D=0;}   // 2 : il vient de se remettre à zéro tout seul
EXP(regle) int xregle(){return Wire.r2E==0x40&&Wire.r2D==8;}
EXP(doublons) int xdoublons(){return doublons;}
EXP(cause) void xcause(int v){raison=v;}
EXP(boot) void xboot(int v){bootBtn=v;}
EXP(recoit) void xrx(int len,int rssi){wifi_pkt_rx_ctrl_t c{};c.rssi=rssi;esp_now_recv_info_t i{io,nullptr,&c};cb(&i,io+6,len);}
static int reponse(){js_web(rep.code,rep.fixe?(const char*)rep.fixe:rep.texte.data(),rep.fixe?rep.taille:rep.texte.size());return rep.code;}
static std::string code(const char*s){static const char*H="0123456789ABCDEF";std::string r;for(;*s;s++){uint8_t c=*s;if(isalnum(c)||c=='.'||c=='-'||c=='_')r+=c;else{r+='%';r+=H[c>>4];r+=H[c&15];}}return r;}   // comme encodeURIComponent
// ce que la page demande : un nom, puis des réglages deux par deux, séparés par des zéros. « direct » : l'état tel qu'il part en direct
EXP(requete) int xweb(int len){io[len]=0;char*p=(char*)io,*e=p+len;std::string path=p,q;p+=path.size()+1;while(p<e){std::string k=p;p+=k.size()+1;q+=(q.empty()?"":"&")+k+"="+code(p);p+=strlen(p)+1;}dem.args=String(q);dem.direct=path=="/direct";
 if(!traite(dem.direct?"/state":path.c_str())){dem.direct=false;return 404;}dem.direct=false;return reponse();}
EXP(change) uint32_t xchange(){Verrou v;return empreinte();}

EXP(rtc) uint8_t* xrtc(){return (uint8_t*)&meute;}
EXP(rtcn) int xrtcn(){return sizeof meute;}
EXP(reveil) void xreveil(int c){reveilCause=c;}
EXP(minuterie) int xmin(){return reveilMs;}
EXP(vite) int xvite(){return viteOn;}
EXP(tenu) int xtenu(){return viteTenu;}
EXP(prise) void xprise(int v){prise=v;}
EXP(etat) int xetat(){return railOn|(deuxTapes?2:0)|(reveilCharge?4:0)|fautes<<8;}
// version du programme envoyé, sa taille ; faute : 1 pas une image, 2 abîmée, 3 pas de marque, 4 sans l'en-tête de la page, 5 coupée en route
EXP(televerse) void xup(int version,int taille,int faute){static uint8_t buf[1436];const bool pris=debutProg(faute!=4);uint32_t s=sommeImage(taille,faute==3?0:version,2);
 for(int o=0;o<taille;){int k=std::min(1436,taille-o);for(int i=0;i<k;i++){uint32_t q=o+i;buf[i]=q<(uint32_t)taille-4?octetImage(q,taille,faute==3?0:version,2):s>>8*(q-taille+4);if(faute==1&&!q)buf[i]=0x20;if(faute==2&&q==30000)buf[i]^=1;}
  if(pris)suiteProg(buf,k);o+=k;if(faute==5&&o>taille/2){if(pris)coupeProg();return;}}
 if(pris)finProg();}
int versionIci(){return VERSION;}
uint8_t octetImage(uint32_t i,uint32_t n,int v,int g){if(!i)return 0xE9;if(i>3&&i<8)return n>>8*(i-4);if(v&&i>=1000&&i<1024)return MARQUE.t[i-1000];if(v&&i==1024)return v;uint32_t x=(i+1)*2654435761u*g;return (x^x>>13)>>9;}
EXP(demarrage) int xdem(){return demarrage;}
EXP(malecrit) int xmal(){return malEcrit;}
EXP(ecritures) int xecr(){return ecritures;}
EXP(abime) void xab(int n){abimeUn=n;}
EXP(somme1) uint32_t xs1(int n){uint32_t s=0;for(int i=0;i<n;i++)s=s*31+lis1(1,i);return s;}
EXP(version) int xver(){return VERSION;}

EXP(courant) int xma(){int m=courantMax;courantMax=0;return m;}

EXP(telephones) void xtel(int n){telephones=n;}

EXP(bleue) int xbleue(){return bleueOn;}
