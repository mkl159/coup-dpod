// Carte Arduino : « ESP32C3 Dev Module », USB CDC On Boot = Enabled (cœur esp32 4.0), bibliothèque Adafruit NeoPixel.
// COUP D'POD, le jeu de réflexes. Le MÊME programme va dans tous les pods.
// Un seul pod est le maître. Pour le choisir : 10 tapes de suite sur un pod sans maître, ou 3 s sur BOOT (après démarrage).
// Sans téléphone : 3 tapes rapides sur un pod éteint, puis une tape par jeu. Avec : la page du maître.
// Maître : Wi-Fi "Coup d'Pod" / mot de passe "tasdupod" au départ, page http://192.168.4.1
#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_image_format.h>
#include <esp_core_dump.h>
#include <esp_app_desc.h>
#include <lwip/sockets.h>
#include <Adafruit_NeoPixel.h>
#include <Update.h>
#include <atomic>
#include <memory>
#include <time.h>
#include <sys/time.h>
#include "page.h"

// ---- Réglages matériels (carte V3) ----
constexpr uint8_t PIN_LED = 10, PIN_LED_EN = 20, PIN_MOTOR = 7, PIN_SDA = 5, PIN_SCL = 6, PIN_INT = 3, PIN_VBAT = 4, PIN_CHRG = 0, PIN_FULL = 1, PIN_VITE = 21, PIN_BOOT = 9, PIN_BLEUE = 8;   // BLEUE : la petite LED de l'ESP32 lui-même, allumée à 0 ; LED_EN : alimentation des LED ; CHRG, FULL : bas quand la puce charge, ou a fini ; VITE : à 0, charge rapide ; en l'air, charge douce
constexpr uint8_t NUM_LEDS = 46;          // SK6812SMINI-ER soudées sur la carte, une tous les 7,5 degrés ; il en manque deux devant la prise USB
constexpr uint8_t TOUR = 48;              // nombre de places sur la couronne, les deux vides comprises
constexpr uint8_t LED_TOP = 28;           // rang, dans la chaîne, de la LED placée juste avant la prise USB : les effets partent de la prise, dans le sens d'une montre
constexpr uint16_t MA_COLOR = 12, MA_REST = 23, MA_MAX = 900, MA_LOW = 500;   // mA : une couleur d'une LED à fond, les 46 LED au repos, ce que donne l'alimentation, et avec une pile basse
constexpr uint8_t CHANNEL = 1;        // canal Wi-Fi commun à tous les pods
constexpr uint8_t ADXL = 0x53;
constexpr uint8_t MAX_PODS = 16;
constexpr uint32_t OFFLINE_MS = 4000;
constexpr uint8_t VERSION = 11;           // à augmenter à chaque programme : le maître signale les pods restés sur un ancien
constexpr uint16_t LOW_MV = 3400, EMPTY_MV = 3150;   // pile faible (15 %) ; pile vide : le pod s'endort pour la protéger

enum Type : uint8_t { HELLO, WELCOME, LIGHT, SHOW, OFF, HIT, MISS, SLEEP, FREE, WATT, CHOIX, MAITRE, NEUF, RECU, VU, PING, EXAM, NOTE };   // EXAM : passe la visite médicale (réponse : un Examen à la place de chief et near) ; NOTE : une ligne pour la boîte noire du maître ; VU : bien reçu (round : de quel ordre, fx : son type) ; PING : un aller-retour, pour mesurer la liaison ; NEUF : un nouveau programme part du maître ; RECU : où en est un pod avec lui ; MAITRE : « je mène un jeu », chaque seconde ; CHOIX : trois tapes sur ce pod, pour jouer sans téléphone ; WATT : « je suis sur le chargeur », pour les autres pods de la pile et pour la page
enum Fx : uint8_t { FIXE, CLIGNOTE, TOURNE, RESPIRE, SABLIER, BOMBE, ARC, JAUGE, CHARGE, DECOMPTE, TRAITS, POINTS, MATCH };   // JAUGE, CHARGE : per = nombre de LED allumées ; DECOMPTE : la couronne se vide, du vert au rouge
// Sans téléphone. TRAITS : per = numéro du jeu, un trait chacun ; POINTS : per LED allumées, une blanche toutes les dix ; MATCH : les bleus (octet bas de per) contre les orange (octet haut)
constexpr uint8_t SEULS = 6;               // les jeux 1 à 6 se jouent seul, les suivants à deux : traits bleus et orange
enum Pb : uint8_t { CAPTEUR = 1, PROGRAMME = 2, PILE = 4, SIGNAL = 8, COUPURE = 16, MUET = 32, PLANTAGE = 64 };   // ce qui ne va pas sur un pod
struct __attribute__((packed)) Msg {
  uint32_t magic;
  uint8_t type, id;
  uint8_t r, g, b, fx, thresh, vib;         // LIGHT : pod à taper ; SHOW : simple signal lumineux
  uint8_t bright, motor, power, sleepMin;   // WELCOME : réglages communs, envoyés chaque seconde ; et dans per, la force qu'il faut pour compter
  uint16_t round, ms, mv, per;              // ms : délai max (0 = sans limite) ou temps de réaction (HIT) ; per : période du clignotement
  uint8_t chief[6];                         // HELLO : le maître à qui ce pod obéit (des zéros : il en cherche un)
  int8_t near[MAX_PODS];                    // WELCOME met la version du maître dans thresh. HELLO : signal reçu des autres pods, en dBm (0 = pas entendu). HELLO met aussi VERSION dans thresh, ses pannes dans vib, sa charge dans bright, et sa fiche : température + 40 dans r, dernier démarrage dans g, mémoire libre (Ko) dans ms, minutes de marche dans per
};
constexpr uint32_t MAGIC = 0x32444F50;
struct Packet { uint8_t mac[6]; int8_t rssi; Msg m; };
struct __attribute__((packed)) Examen {   // ce qu'un pod mesure sur lui-même. 22 octets au plus : il voyage à la place de chief et near
  uint8_t id;                    // le nom que donne le capteur : 0xE5, ou 0 s'il ne répond pas
  int16_t x, y, z;               // mg, pod immobile
  uint16_t bruit, secousse;      // mg : agitation au repos, puis pendant que le vibreur tourne
  uint16_t pile, led, vib;       // mV : au repos, puis les 46 LED allumées, puis le vibreur en marche
  uint8_t broches, temp, fin;    // INT, CHRG, FULL, BOOT, un bit chacun, 1 = haut ; température + 40 ; 1 : c'est fini
};
struct Plantage { uint8_t version, raison, cause; char tache; uint32_t elf, a[5]; };   // elf : début de l'empreinte du programme ; a : l'endroit, qui l'appelait, puis trois adresses retrouvées dans la pile
struct Tel;   // un téléphone relié à la page ; annoncé ici parce qu'Arduino annonce toutes les fonctions en haut du fichier
struct Cfg { uint8_t bright, motor, power, sleepMin; int8_t ref; uint8_t branche, dalto; } cfg = {255, 180, WIFI_POWER_8_5dBm, 5, -48, 0, 0};   // moteur 3 V sur la pile : 180 max ; ref : signal à 1 m ; branche : les pods en charge jouent aussi ; dalto : jamais de vert contre du rouge (nouveau champ : toujours à la fin)

QueueHandle_t rxq;
Adafruit_NeoPixel leds(NUM_LEDS, PIN_LED, NEO_GRB + NEO_KHZ800);
Preferences prefs;
DNSServer dns;
const uint8_t BCAST[6] = {255, 255, 255, 255, 255, 255};
bool isMaster = false, hasAdxl = false, busy = false;   // busy : une partie est en cours quelque part
uint8_t faults = 0;                                     // pannes vues par ce pod lui-même
long naissance = 0;                                     // tiré au sort à chaque démarrage : la page voit que le maître est reparti de zéro
struct Fiche { uint8_t temp, why; uint16_t ram, up; } fiche = {};   // l'état de la carte, pour la page : température + 40, dernier démarrage, mémoire libre en Ko, minutes de marche
uint16_t retard = 0;                                    // ms : le plus long tour de boucle de la dernière partie
uint8_t charge = 0;                                     // 0 : sur pile, 1 : en charge, 2 : plein
uint16_t myMv = 0;
uint32_t lastUse = 0, lastTap = 0, byeAt = 0, rebootAt = 0;
uint8_t bye = 0;                                        // message d'adieu du maître : SLEEP ou FREE

TaskHandle_t jeuTache;
SemaphoreHandle_t cle;                                  // le jeu et le serveur web, chacun dans sa tâche, touchent aux mêmes variables : chacun prend la clé à son tour
struct Verrou { Verrou() { xSemaphoreTake(cle, portMAX_DELAY); } ~Verrou() { xSemaphoreGive(cle); } };
bool sieste = false;                                    // endormi sur le chargeur, réveillé une seconde par sa minuterie

int32_t depuis(uint32_t date, uint32_t now) { return now - date; }   // ms écoulées. Négatif d'une milliseconde ou deux si « date » vient d'être notée : l'horloge avance pendant un tour de boucle. Ne jamais comparer « now - date » sans signe : -1 deviendrait 49 jours
uint32_t stamp() { uint32_t t = millis(); return t ? t : 1; }   // une date jamais nulle, et jamais dans le futur

// ---- Boîte noire : de quoi comprendre, en direct ou après coup, ce qui s'est passé. Lue par la page (Réglages) et par outils/canal.py, à l'adresse /noire. Ni nom, ni mot de passe dedans. ----
// Les premières (avant N_DETAIL) sont des ennuis : le maître les garde dans la flash, elles survivent à une pile débranchée. Ne changer aucun numéro : canal.py les connaît.
enum Quoi : uint8_t { N_DEMARRE, N_PLANTE, N_COUPE, N_PERDU, N_PANNE, N_MAJ, N_DETAIL = 10, N_REVENU = 10, N_PARTI, N_GUERI, N_PARTIE, N_REGLAGE, N_FINIE, N_ALLUME, N_TAPE, N_RATE, N_REPETE, N_CHOC, N_PILE, N_PRISE, N_LENT, N_MEMOIRE, N_MENU, N_TELS, N_VISITE, N_CAPTEUR, N_FORCE };
struct __attribute__((packed)) Note { uint32_t t; uint8_t quoi, pod; int16_t a, b; };
constexpr uint16_t NOTES = 600, PAQUET = 150;
constexpr uint8_t ENNUIS = 40;
constexpr uint32_t DATE_SURE = 1700000000;   // en dessous, personne n'a donné l'heure : ce sont des secondes de marche
Note notes[NOTES];
uint32_t nNotes = 0, ennuisAvant = 0, canalAt = 0;      // canalAt : dernière fois que quelqu'un a écouté en direct
struct __attribute__((packed)) { uint32_t n; Note d[ENNUIS]; } ennuis = {};
bool ennuiNeuf = false;
void note(uint8_t quoi, uint8_t pod = 0, int16_t a = 0, int16_t b = 0) {
  if (!isMaster) return;
  notes[nNotes++ % NOTES] = {(uint32_t)millis(), quoi, pod, a, b};
  if (quoi >= N_DETAIL) return;
  const uint32_t t = time(nullptr);
  for (uint32_t i = ennuis.n; i-- > ennuisAvant && i + 8 >= ennuis.n;) { const Note& e = ennuis.d[i % ENNUIS]; if (e.quoi == quoi && e.pod == pod && e.a == a && t - e.t < 600) return; }   // un faux contact ne doit pas remplir la liste
  ennuis.d[ennuis.n++ % ENNUIS] = {t, quoi, pod, a, b};
  ennuiNeuf = true;
}

// ---- Radio ----
void addPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = CHANNEL;
  p.ifidx = isMaster && !sieste ? WIFI_IF_AP : WIFI_IF_STA;
  esp_now_add_peer(&p);
}
Msg make(Type t) { Msg m = {}; m.magic = MAGIC; m.type = t; return m; }
void sendTo(const uint8_t* mac, const Msg& m) { esp_now_send(mac, (const uint8_t*)&m, sizeof m); }
constexpr uint32_t MAGIC_BLOC = 0x3342504D;
constexpr uint16_t BLOC = 240;             // un message radio porte 250 octets au plus
struct __attribute__((packed)) Bloc { uint32_t magic; uint16_t lot, n; uint8_t d[BLOC]; };
QueueHandle_t blocs = nullptr;             // n'existe que pendant une mise à jour
extern uint8_t chief[6];
void onRx(const esp_now_recv_info_t* info, const uint8_t* data, int len) {   // tâche Wi-Fi : on met juste en file
  if (len == sizeof(Bloc)) {   // un morceau du nouveau programme : seulement celui de notre maître
    if (blocs && !memcmp(info->src_addr, chief, 6) && !memcmp(data, &MAGIC_BLOC, 4)) xQueueSend(blocs, data, 0);
    return;
  }
  if (len != sizeof(Msg)) return;
  Packet p;
  memcpy(p.mac, info->src_addr, 6);
  p.rssi = info->rx_ctrl->rssi;
  memcpy(&p.m, data, sizeof(Msg));
  if (p.m.magic == MAGIC) xQueueSend(rxq, &p, 0);
}

// ---- Capteurs ----
bool wr(uint8_t dev, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(dev); Wire.write(reg); Wire.write(v);
  return Wire.endTransmission() == 0;
}
uint16_t rd(uint8_t dev, uint8_t reg, uint8_t n) {
  Wire.beginTransmission(dev); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  Wire.requestFrom(dev, n);
  uint16_t v = 0;
  while (Wire.available()) v = v << 8 | Wire.read();
  return v;
}
constexpr uint8_t ACCORD = 9;              // jusqu'à cette version, on ne se répond pas « bien reçu » : inutile de répéter
void ouvreBus() { Wire.begin(PIN_SDA, PIN_SCL, 400000); Wire.setTimeOut(5); }   // 5 ms : un capteur absent ne doit pas retenir le jeu
volatile bool tapped = false;
uint8_t forceIci = 40;                     // ce qu'il faut en ce moment pour qu'un choc compte, en 62,5 mg
bool bavard = false;                       // quelqu'un écoute en direct : le capteur raconte chaque choc, même trop faible
volatile uint32_t tapAt = 0;
uint8_t reprises = 0;                      // combien de fois il a fallu régler le capteur de nouveau
void IRAM_ATTR onTap() { if (!tapped) { tapAt = millis(); tapped = true; } }
void clearTap() { if (hasAdxl) rd(ADXL, 0x30, 1); tapped = false; }
void initSensors() {
  hasAdxl = rd(ADXL, 0x00, 1) == 0xE5;
  if (!hasAdxl) return;
  pinMode(PIN_BLEUE, INPUT);   // la LED bleue ne sert que sans capteur
  wr(ADXL, 0x2C, 0x0D);  // 800 Hz
  wr(ADXL, 0x31, 0x0B);  // +/-16 g
  wr(ADXL, 0x1D, forceIci = 40);    // seuil de frappe : 62,5 mg par unité
  wr(ADXL, 0x21, 80);    // durée max d'un choc : 50 ms
  wr(ADXL, 0x22, 0); wr(ADXL, 0x23, 0);  // pas de double tape
  wr(ADXL, 0x2A, 0x07);  // axes X, Y, Z
  wr(ADXL, 0x2F, 0x00);  // tout sur INT1
  wr(ADXL, 0x2E, 0x40);  // interruption "tap"
  wr(ADXL, 0x38, bavard ? 0x80 : 0);
  wr(ADXL, 0x2D, 0x08);  // mesure
  pinMode(PIN_INT, INPUT);
  attachInterrupt(PIN_INT, onTap, RISING);
  clearTap();
}
bool lisXYZ(int16_t* v) {   // l'accélération, en mg
  Wire.beginTransmission(ADXL); Wire.write(0x32);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(ADXL, (uint8_t)6) != 6) return false;
  for (uint8_t i = 0; i < 3; i++) { const uint8_t bas = Wire.read(), haut = Wire.read(); v[i] = (int16_t)(bas | haut << 8) * 39 / 10; }
  return true;
}
void regleForce(uint8_t f) { if (hasAdxl && f) wr(ADXL, 0x1D, forceIci = f); }   // 0 : un maître d'avant ne le dit pas
void ecouteChocs(bool on) { if (on != bavard) { bavard = on; if (hasAdxl) wr(ADXL, 0x38, on ? 0x80 : 0); } }   // 0x80 : il garde ses 32 dernières mesures
bool capteurRegle() { return rd(ADXL, 0x2E, 1) == 0x40 && rd(ADXL, 0x2D, 1) == 0x08; }   // un choc sur ses fils peut le remettre à zéro : il répond encore, mais ne sent plus les tapes
void debloque() {   // un capteur coupé au milieu d'une phrase peut garder le fil SDA à 0 : neuf coups d'horloge le libèrent
  Wire.end();
  pinMode(PIN_SDA, INPUT_PULLUP); pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  for (uint8_t i = 0; i < 9; i++) { digitalWrite(PIN_SCL, LOW); delayMicroseconds(5); digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5); }
  ouvreBus();
}
uint16_t batteryMv() {   // pont diviseur 100k/100k
  uint32_t mv = 0;
  for (uint8_t i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_VBAT);
  mv /= 4;
  return mv > 2500 ? mv : 0;
}

uint8_t readCharge() { return !digitalRead(PIN_CHRG) ? 1 : !digitalRead(PIN_FULL) ? 2 : 0; }
uint8_t gauge(uint16_t mv) { return mv ? constrain((mv - 3200) * (long)NUM_LEDS / 900, 1, NUM_LEDS) : NUM_LEDS; }   // niveau de pile, en nombre de LED

// ---- Charge partagée : toute la pile de pods boit au même câble, et les aimants ne portent que 2 A ----
constexpr int MA_DOUCE = 120, MA_VITE = 375, MA_CABLE = 2000;   // mA : R3 (10 kΩ) seule ; avec R18 (4,7 kΩ) ; pour toute la pile
constexpr uint32_t SIESTE_MS = 20000, APPEL_MS = 26000;         // endormi, il donne des nouvelles toutes les 20 s ; un appel dure un peu plus, pour entendre tout le monde
constexpr uint8_t VOISINS = 24, RAPPEL = 30;                    // un appel complet toutes les 30 siestes, soit 10 minutes
struct Voisin { uint32_t uid; uint8_t pal; bool vu; };          // un autre pod en charge ; pal : son niveau, par paliers de 100 mV
RTC_DATA_ATTR struct { Voisin v[VOISINS]; uint8_t n, pal, siestes; bool vite, voyage; } meute = {};   // survit au sommeil
uint32_t vuAt[VOISINS] = {}, appelAt = 0, replyAt = 0;
uint32_t uid() { return ESP.getEfuseMac() >> 16; }
void vite(bool on) {
  if (on) { pinMode(PIN_VITE, OUTPUT); digitalWrite(PIN_VITE, LOW); } else pinMode(PIN_VITE, INPUT);
  meute.vite = on;
}
void forget(uint8_t i) { meute.v[i] = meute.v[--meute.n]; vuAt[i] = vuAt[meute.n]; }
bool myTurn() {   // les plus vides en charge rapide, les autres en charge douce : le total reste sous MA_CABLE
  int n = meute.n + 1, before = 0, fast = (MA_CABLE - n * MA_DOUCE) / (MA_VITE - MA_DOUCE);
  for (uint8_t i = 0; i < meute.n; i++) before += meute.v[i].pal < meute.pal || (meute.v[i].pal == meute.pal && meute.v[i].uid < uid());
  return before < fast;
}
void sayCharge(bool asleep) {
  Msg m = make(WATT);
  uint32_t u = uid();
  m.round = u; m.per = u >> 16; m.bright = charge; m.fx = asleep; m.r = meute.vite; m.g = meute.pal; m.mv = myMv;
  sendTo(BCAST, m);
}
void hearCharge(const Msg& m, bool answer) {
  uint32_t u = m.round | (uint32_t)m.per << 16;
  uint8_t i = 0;
  while (i < meute.n && meute.v[i].uid != u) i++;
  if (m.bright != 1) { if (i < meute.n) forget(i); }              // plein ou débranché : il ne prend plus rien
  else if (i < VOISINS) { if (i == meute.n) meute.n++; meute.v[i] = {u, m.g, true}; vuAt[i] = millis(); }
  if (m.fx && answer && charge == 1 && !replyAt) replyAt = (millis() + random(10, 150)) | 1;   // il se rendort dans un instant : on lui dit vite qu'on est là
}
void measureCharge() { if (charge == 1 && myMv > 3000) meute.pal = max<int>(meute.pal, (myMv - 3000) / 100); }   // ne fait que monter : personne ne change d'avis toutes les secondes

// ---- Lumière ----
bool rail = false;      // les LED ne sont alimentées que quand elles servent : éteintes, elles videraient la pile en quelques jours
uint32_t darkAt = 0;
uint8_t px[NUM_LEDS][3] = {};   // l'image voulue, avant la luminosité et la limite de courant
uint8_t at(uint8_t i) { return i < LED_TOP ? LED_TOP - 1 - i : NUM_LEDS + LED_TOP - 1 - i; }   // i-ème LED après la prise USB, vue de dessus -> rang dans la chaîne
uint16_t maxMa() { return myMv ? constrain(MA_LOW + (myMv - 3300) * 4L / 3, MA_LOW, MA_MAX) : MA_LOW; }
void push(bool any) {
  if (any && !rail) { digitalWrite(PIN_LED_EN, HIGH); rail = true; delay(12); }   // le temps que les 4,3 V s'établissent
  uint32_t sum = 0, k = cfg.bright;
  for (auto& p : px) sum += p[0] + p[1] + p[2];
  if (sum) k = min<uint32_t>(k, (maxMa() - MA_REST) * 65025UL / MA_COLOR / sum);   // trop de courant (blanc, jaune) : tout baisse, la couleur reste
  if (rail) {
    for (uint8_t i = 0; i < NUM_LEDS; i++) leds.setPixelColor(at(i), px[i][0] * k / 255, px[i][1] * k / 255, px[i][2] * k / 255);
    leds.show();
  }
  if (!hasAdxl) { pinMode(PIN_BLEUE, OUTPUT); digitalWrite(PIN_BLEUE, sum ? LOW : HIGH); }   // ESP32 nu, pour essayer : sa LED bleue remplace la couronne, et BOOT la tape
  darkAt = any ? 0 : stamp();
}
void railOff() { digitalWrite(PIN_LED_EN, LOW); rail = false; }
struct Anim { bool on; uint8_t r, g, b, fx; uint16_t per, ms; uint32_t at, frame, phase; } anim = {};
void put(uint8_t i, uint8_t r, uint8_t g, uint8_t b, uint8_t k = 255) { px[i][0] = r * k / 255; px[i][1] = g * k / 255; px[i][2] = b * k / 255; }
void hue(uint8_t i, uint16_t h, uint8_t k) { uint32_t c = leds.gamma32(leds.ColorHSV(h)); put(i, c >> 16, c >> 8, c, k); }
void draw(uint32_t now) {
  uint32_t e = max<int32_t>(0, depuis(anim.at, now)), per = max<uint16_t>(anim.per, 350);   // jamais plus de 3 éclats par seconde
  uint8_t k = 255;
  if (anim.fx == CLIGNOTE) k = e % per < per / 2 ? 255 : 0;
  if (anim.fx == RESPIRE) k = 30 + 225 * abs((int32_t)(2 * (e % per)) - (int32_t)per) / per;
  if (anim.fx == BOMBE || anim.fx == DECOMPTE) {   // de plus en plus vite jusqu'à la limite
    uint32_t p = anim.ms ? 900 - 550 * min<uint32_t>(e, anim.ms) / anim.ms : 900;
    anim.phase += max<int32_t>(0, depuis(anim.frame, now)) * 1000 / p;
    k = anim.phase % 1000 < 500 ? 255 : anim.fx == BOMBE ? 0 : 60;   // DECOMPTE : on voit toujours ce qui reste
  }
  uint8_t head = (e % per) * TOUR / per;
  uint8_t left = anim.ms ? NUM_LEDS - min<uint32_t>(NUM_LEDS - 1, e * NUM_LEDS / anim.ms) : NUM_LEDS;
  for (uint8_t i = 0; i < NUM_LEDS; i++) {
    if (anim.fx == ARC) { hue(i, e * 30 + (i + 1) * 65536 / TOUR, 255); continue; }
    if (anim.fx == DECOMPTE) { hue(i, 21845UL * left / NUM_LEDS, i < left ? k : 0); continue; }
    if (anim.fx == TOURNE) { uint8_t d = (head + TOUR - i - 1) % TOUR; k = d < 14 ? 255 * (14 - d) * (14 - d) / 196 : 0; }   // une comète et sa traîne
    if (anim.fx == SABLIER) k = i < left ? 255 : 0;
    if (anim.fx == JAUGE) k = i < anim.per ? 255 : 0;
    if (anim.fx == TRAITS) { k = i % 6 < 3 && i / 6 < anim.per ? 255 : 0; if (anim.per > SEULS && i / 6 % 2) { put(i, 255, 90, 0, k); continue; } }   // trois LED, trois vides : huit traits font le tour
    if (anim.fx == POINTS) { k = i < anim.per ? 255 : 0; if (i % 10 == 9) { put(i, 255, 255, 255, k); continue; } }
    if (anim.fx == MATCH) { if (i < (anim.per & 255)) put(i, 0, 120, 255); else put(i, 255, 90, 0, i >= NUM_LEDS - (anim.per >> 8) ? 255 : 0); continue; }
    if (anim.fx == CHARGE) { uint8_t d = (e / 20 + TOUR - i - 1) % TOUR; k = i < anim.per ? 255 : d < 8 ? 120 >> d / 2 : 0; }   // le niveau, et un point qui file dans le vide
    put(i, anim.r, anim.g, anim.b, k);
  }
  push(true);
  anim.frame = now;
}
void animate(uint8_t r, uint8_t g, uint8_t b, uint8_t fx, uint16_t per, uint16_t ms) {
  uint32_t now = millis();
  anim = {true, r, g, b, fx, per, ms, now, now, 0};
  draw(now);
}
void color(uint8_t r, uint8_t g, uint8_t b) { anim.on = false; for (uint8_t i = 0; i < NUM_LEDS; i++) put(i, r, g, b); push(r | g | b); }

// ---- Partie "pod" (le maître est aussi un pod) ----
uint8_t masterMac[6];
uint8_t chief[6] = {};             // un pod n'obéit qu'à son maître : deux jeux allumés côte à côte ne se mélangent pas
uint8_t ancien[6] = {};            // devenu maître par dix tapes : celui qu'il suivait avant
bool noChief(const uint8_t* m) { for (uint8_t i = 0; i < 6; i++) if (m[i]) return false; return true; }
void follow(const uint8_t* m) { memcpy(chief, m, 6); prefs.putBytes("chef", chief, 6); }
void unfollow() { memset(chief, 0, 6); prefs.remove("chef"); }
bool linked = false, lit = false;
uint32_t lastWelcome = 0, litAt = 0, motorOff = 0, motorQuiet = 0, showUntil = 0;
uint16_t litRound = 0, litMs = 0;
uint8_t myId = 0;
int8_t near[MAX_PODS] = {};        // signal des autres pods, lissé
uint32_t nearAt[MAX_PODS] = {};
void hear(uint8_t id, int8_t rssi) {
  if (id >= MAX_PODS || !rssi) return;
  near[id] = near[id] ? (near[id] * 3 + rssi) / 4 : rssi;
  nearAt[id] = millis();
}
void forgetSilent() { for (uint8_t i = 0; i < MAX_PODS; i++) if (near[i] && millis() - nearAt[i] > OFFLINE_MS) near[i] = 0; }
void fromPod(uint8_t id, const Msg& m);   // traitement côté maître
void senti(uint8_t i, uint16_t mg, uint8_t sort);
void sleepNow(bool travel);

void motor(uint16_t ms) {
  if (!cfg.motor) return;
  analogWrite(PIN_MOTOR, cfg.motor);
  motorOff = (millis() + ms) | 1;
}
void applyCfg(uint8_t bright, uint8_t motorPwm, uint8_t power, uint8_t sleepMin) {
  if (power != cfg.power) WiFi.setTxPower((wifi_power_t)power);
  bool redo = bright != cfg.bright && rail && !darkAt;
  cfg.bright = bright;
  if (redo) push(true);
  cfg.motor = motorPwm; cfg.power = power; cfg.sleepMin = sleepMin;
}
struct { Msg m; uint32_t at; uint8_t reste; } rapport = {};   // la dernière nouvelle donnée au maître, répétée tant qu'il n'a pas dit « bien reçu »
uint8_t chefV = 0;                 // version du maître
void relie(const uint8_t* mac) {   // tout ce qui vient de notre maître prouve qu'il est là
  lastWelcome = lastUse = millis();
  if (linked) return;
  memcpy(masterMac, mac, 6); addPeer(mac); linked = true;
}
void report(Type t, uint16_t ms) {
  Msg m = make(t);
  m.round = litRound; m.ms = ms;
  if (isMaster) { fromPod(0, m); return; }
  rapport = {m, millis(), (uint8_t)(chefV > ACCORD ? 30 : 0)};
  if (linked) sendTo(masterMac, m);
}
void redis(uint32_t now) {         // d'abord toutes les 30 ms, puis plus calmement : s'il est hors de portée, on ne sature pas la radio
  if (!rapport.reste || !linked || depuis(rapport.at, now) < (rapport.reste > 20 ? 30 : 100)) return;
  rapport.at = now; rapport.reste--;
  sendTo(masterMac, rapport.m);
}
// ---- Visite médicale : le pod se contrôle tout seul en une seconde et demie. Immobile et éteint, il lit la gravité ; les 46 LED allumées, sa pile doit baisser un peu ; le vibreur en marche, le capteur doit le sentir. ----
Plantage crash = {};               // le dernier plantage de ce pod, gardé dans sa flash
bool crashNeuf = false;            // il vient d'avoir lieu
struct { uint8_t etape; uint16_t round, n, nmv; uint32_t at, mv; int32_t s[3]; int64_t q; Examen r; } vis = {};
void mesure() {
  int16_t v[3];
  if (hasAdxl && lisXYZ(v)) { vis.n++; for (uint8_t k = 0; k < 3; k++) { vis.s[k] += v[k]; vis.q += (int32_t)v[k] * v[k]; } }
  vis.mv += batteryMv(); vis.nmv++;
}
uint16_t agitation() {             // écart type des trois axes réunis, en mg
  if (!vis.n) return 0;
  int64_t m = 0;
  for (int32_t s : vis.s) m += (int64_t)s * s / vis.n;
  return sqrtf(max<int64_t>(0, vis.q - m) / vis.n);
}
uint16_t tension() { return vis.nmv ? vis.mv / vis.nmv : 0; }
void apres(uint8_t etape) { vis.etape = etape; vis.n = vis.nmv = 0; vis.mv = 0; vis.q = 0; memset(vis.s, 0, sizeof vis.s); }
uint8_t avis(const Examen& e) {    // ce qui ne va pas : 1 capteur, 2 vibreur, 4 LED, 8 pile. Seuils choisis par le calcul, à confirmer sur les premiers pods complets
  const float g = sqrtf((float)e.x * e.x + (float)e.y * e.y + (float)e.z * e.z);
  const bool capteur = e.id == 0xE5 && g > 800 && g < 1250;
  return !capteur | (capteur && e.secousse < max<int>(25, e.bruit * 2)) << 1 | (e.pile && e.broches & 2 && e.pile - e.led < 12) << 2 | (e.pile && e.pile < LOW_MV) << 3;
}
void recoisExamen(uint8_t i, const Examen& e);   // côté maître
void raconte(uint8_t quoi, int16_t a, int16_t b);
void examine(uint32_t now) {
  const int32_t t = depuis(vis.at, now);
  Examen& e = vis.r;
  if (vis.etape == 1 && t >= 250) apres(2);
  else if (vis.etape == 2) {
    mesure();
    if (t < 550) return;
    if (vis.n) { e.x = vis.s[0] / vis.n; e.y = vis.s[1] / vis.n; e.z = vis.s[2] / vis.n; }
    e.bruit = agitation(); e.pile = tension();
    const uint8_t b = cfg.bright;
    cfg.bright = 255; color(255, 255, 255); cfg.bright = b;
    apres(3);
  } else if (vis.etape == 3 && t >= 700) {
    mesure();
    if (t < 900) return;
    e.led = tension();
    color(0, 0, 0);
    analogWrite(PIN_MOTOR, max<uint8_t>(cfg.motor, 140)); motorOff = (now + 560) | 1;
    apres(4);
  } else if (vis.etape == 4 && t >= 1100) {
    mesure();
    if (t < 1440) return;
    e.secousse = agitation(); e.vib = tension();
    e.id = hasAdxl ? rd(ADXL, 0x00, 1) : 0; e.temp = fiche.temp; e.fin = 1;
    e.broches = digitalRead(PIN_INT) | digitalRead(PIN_CHRG) << 1 | digitalRead(PIN_FULL) << 2 | digitalRead(PIN_BOOT) << 3;
    vis.etape = 0;
    if (avis(e)) animate(255, 90, 0, CLIGNOTE, 500, 0); else animate(0, 255, 0, FIXE, 0, 0);
    showUntil = (now + 1500) | 1;
    if (isMaster) { recoisExamen(0, e); return; }
    Msg m = make(EXAM);
    m.round = vis.round; memcpy((uint8_t*)&m + offsetof(Msg, chief), &e, sizeof e);
    rapport = {m, now, 30};
    if (linked) sendTo(masterMac, m);
    if (crash.raison) raconte(N_PLANTE, 1, 0);
  }
}
void raconte(uint8_t quoi, int16_t a, int16_t b) {   // une ligne de plus dans la boîte noire du maître. Pas répétée : si elle se perd, tant pis
  if (isMaster) { note(quoi, 0, a, b); if (quoi == N_CHOC) senti(0, a, b); return; }
  if (!linked || chefV < 10) return;
  Msg m = make(NOTE);
  m.fx = quoi; m.ms = a; m.mv = b;
  if (quoi == N_PLANTE) { m.thresh = crash.version; m.vib = crash.raison; m.r = crash.cause; m.g = crash.tache; m.round = crash.elf; m.per = crash.elf >> 16; memcpy((uint8_t*)&m + offsetof(Msg, chief), crash.a, sizeof crash.a); }
  sendTo(masterMac, m);
}
// En direct : la force de chaque choc, et ce qu'on en a fait. 0 compté, 1 pod éteint, 2 notre vibreur, 3 trop tôt après l'allumage, 4 trop faible
struct { uint16_t pic; uint8_t sort; uint32_t at; } choc = {0, 4, 0};
void suisChocs(uint32_t now) {
  if (!bavard || !hasAdxl || vis.etape) { choc = {0, 4, 0}; return; }
  int16_t v[3];
  for (uint8_t n = rd(ADXL, 0x39, 1) & 63; n && lisXYZ(v); n--) {
    const uint16_t f = max(abs(v[0]), max(abs(v[1]), abs(v[2])));   // l'axe le plus secoué, comme le capteur
    if (f < 1400) continue;   // un peu sous le réglage le plus léger (1,5 g)
    choc.pic = max(choc.pic, f); choc.at = now;
  }
  if (!choc.pic || depuis(choc.at, now) < 40) return;
  if (choc.sort != 4 || !motorOff) raconte(N_CHOC, choc.pic, choc.sort);
  choc = {0, 4, 0};
}
void podCommand(const Msg& m) {
  static uint16_t dernier = 0;     // numéro du dernier ordre : répété, il ne compte qu'une fois
  if (m.type == VU) { if (m.fx == rapport.m.type && m.round == rapport.m.round) rapport.reste = 0; return; }
  if (m.type == PING) { sendTo(masterMac, m); return; }
  if (m.round && (m.type == LIGHT || m.type == SHOW || m.type == OFF || m.type == EXAM)) {
    if (!isMaster) { Msg v = make(VU); v.round = m.round; v.fx = m.type; sendTo(masterMac, v); }
    if (m.round == dernier) return;
    dernier = m.round;
    rapport.reste = 0;             // le maître est passé à la suite
    if (vis.etape) { vis.etape = 0; analogWrite(PIN_MOTOR, 0); motorOff = 0; }
  }
  switch (m.type) {
    case LIGHT:
      regleForce(m.thresh);
      showUntil = 0;
      animate(m.r, m.g, m.b, m.fx, m.per, m.ms);
      clearTap();
      litAt = millis(); litRound = m.round; litMs = m.ms; lit = true;
      break;
    case SHOW:
      if (lit && !m.round) break;  // maître d'avant la version 10 : on ne sait pas si l'ordre d'éteindre s'est perdu
      lit = false;
      regleForce(m.thresh);
      animate(m.r, m.g, m.b, m.fx, m.per, m.ms);
      showUntil = (millis() + m.ms) | 1;
      if (m.vib) motor(200);
      break;
    case OFF: lit = false; showUntil = 0; color(0, 0, 0); break;
    case EXAM: lit = false; showUntil = 0; color(0, 0, 0); analogWrite(PIN_MOTOR, 0); motorOff = 0; vis = {}; vis.etape = 1; vis.round = m.round; vis.at = millis(); break;
    case SLEEP: sleepNow(true); break;
    case FREE: unfollow(); break;             // le maître s'en va : on suivra le prochain
  }
}
void podLoop() {
  uint32_t now = millis();
  if (motorOff && (int32_t)(now - motorOff) >= 0) { analogWrite(PIN_MOTOR, 0); motorOff = 0; motorQuiet = now + 60; }
  if (showUntil && (int32_t)(now - showUntil) >= 0) { showUntil = 0; color(0, 0, 0); }
  if (anim.on && anim.fx != FIXE && depuis(anim.frame, now) >= 20) draw(now);
  if (rail && darkAt && (int32_t)(now - darkAt) > 2000) railOff();
  static uint8_t drum = 0;   // tapes rapides sur un pod éteint. Trois : jouer sans téléphone. Cinq : chut…
  static uint32_t drumAt = 0;
  if (tapped) {
    uint32_t at = tapAt;
    clearTap();
    bool real = !motorOff && (int32_t)(at - motorQuiet) >= 0, alone = !isMaster && !linked && (!lastWelcome || now - lastWelcome > 10000);
    if (real) { lastUse = lastTap = now; drum = !lit && at - drumAt < 700 ? drum + 1 : 1; drumAt = at; }
    if (real && drum == 5 && !lit && !busy) { animate(0, 0, 0, ARC, 0, 0); showUntil = (now + 4000) | 1; motor(300); if (alone) { memcpy(ancien, chief, 6); unfollow(); } }   // seul : il se cherche un nouveau maître
    if (real && drum == 10 && alone) { prefs.putBool("master", true); if (!noChief(ancien)) prefs.putBytes("chef", ancien, 6); animate(0, 0, 255, TOURNE, 600, 0); showUntil = 0; rebootAt = (now + 1500) | 1; }   // dix tapes : c'est lui le maître
    if (real && drum == 20 && isMaster && !busy && !WiFi.softAPgetStationNum()) { prefs.remove("ssid"); prefs.remove("pass"); animate(255, 255, 255, TOURNE, 600, 0); showUntil = 0; rebootAt = (now + 1500) | 1; }   // mot de passe perdu
    // Ni les vibrations de notre moteur, ni un rebond juste après l'allumage ne comptent comme une frappe.
    if (lit && real && (int32_t)(at - litAt) >= 100) {
      lit = false; color(0, 0, 0); motor(80);
      report(HIT, min<uint32_t>(at - litAt, 65535));
      choc.sort = 0;
    } else choc.sort = !real ? 2 : lit ? 3 : 1;
    choc.pic = max<uint16_t>(choc.pic, forceIci * 125 / 2); choc.at = now;   // il s'est déclenché : c'était au moins ça, même si nos mesures ont raté le sommet
  } else if (hasAdxl && digitalRead(PIN_INT)) clearTap();   // évite un INT1 resté bloqué haut
  if (drum && (int32_t)(now - drumAt) > 700) {   // la suite de tapes est finie
    if ((drum == 3 || drum == 4) && !lit && !busy && !charge) {   // pas sur le chargeur : empiler les pods fait des chocs
      if (isMaster || linked) for (uint8_t i = isMaster || chefV > ACCORD ? 2 : 0; i < 3; i++) report(CHOIX, 0);   // à un ancien maître, trois fois : un message peut se perdre
      else { animate(170, 0, 255, CLIGNOTE, 700, 0); showUntil = (now + 2100) | 1; }   // violet : il ne trouve pas son maître
    }
    drum = 0;
  }
  if (lit && litMs && depuis(litAt, now) >= (int32_t)litMs) { lit = false; color(0, 0, 0); report(MISS, 0); }
  redis(now);
  if (vis.etape) examine(now); else suisChocs(now);
}

// ---- Nouveau programme par radio, côté pod. Le maître l'envoie à tous à la fois ; chacun le range à côté du sien, redemande ce qui lui manque, le vérifie, et attend le signal pour en changer. ----
// Rien n'est perdu si ça coupe : tant que tout n'est pas vérifié, le pod garde son programme. Et si le nouveau plante au démarrage, la puce remet l'ancien (verifyRollbackLater).
// NEUF : round = numéro de l'envoi, ms et mv = taille, per = version, fx = 0 on arrête, 1 prépare-toi, 2 change de programme ; vib : même si tu as déjà cette version.
// RECU : round, fx = état, ms = blocs reçus, per = premier bloc manquant, near = ceux qui manquent parmi les 128 à partir de lui.
// Pour que les pods et le maître se comprennent toujours d'une version à l'autre : ne jamais changer Msg, Bloc, ni le sens de HELLO, WELCOME, NEUF et RECU.
struct Marque { char t[24]; uint8_t v; };
extern const Marque MARQUE = {"Coup d'Pod, programme n", VERSION};   // le maître la cherche dans le fichier : un programme fait pour un autre appareil est refusé
enum Etape : uint8_t { RIEN, EFFACE, RECOIT, PRET, REPART, RATE, PERDU, VIEUX, ABSENT };   // les trois derniers ne servent qu'au maître
struct { uint8_t etat, essais; uint16_t lot, nb, recus, premier; uint32_t taille, efface, vu, dit, peint; const esp_partition_t* ou; uint8_t* a; } neuf = {};
extern "C" bool verifyRollbackLater() { return true; }
void sure() { static bool dit = false; if (!dit) { dit = true; esp_ota_mark_app_valid_cancel_rollback(); } }   // il tourne bien : on le garde
bool has(const uint8_t* a, uint16_t n) { return a[n >> 3] >> (n & 7) & 1; }
bool imageOk(const esp_partition_t* p, uint32_t* size = nullptr) {   // toute l'image est relue, et son empreinte recalculée
  esp_partition_pos_t pos = {p->address, p->size};
  esp_image_metadata_t meta = {};
  if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK) return false;
  if (size) *size = meta.image_len;
  return true;
}
void quitNeuf() {
  if (!neuf.etat) return;
  if (blocs) { QueueHandle_t q = blocs; blocs = nullptr; delay(5); vQueueDelete(q); }
  free(neuf.a);
  neuf = {};
  busy = false; showUntil = 0; color(0, 0, 0);
}
void effaceNeuf() { neuf.etat = EFFACE; neuf.efface = neuf.recus = neuf.premier = 0; memset(neuf.a, 0, neuf.nb / 8 + 1); }
void hearNeuf(const Msg& m) {
  uint32_t now = millis(), taille = m.ms | (uint32_t)m.mv << 16;
  if (m.fx != 1) {
    if (neuf.lot != m.round || !neuf.etat) return;
    if (!m.fx) quitNeuf();
    else if (neuf.etat == PRET) { neuf.etat = esp_ota_set_boot_partition(neuf.ou) == ESP_OK ? REPART : RATE; neuf.dit = 0; if (neuf.etat == REPART) rebootAt = (now + 600) | 1; }
    return;
  }
  if (neuf.etat && neuf.lot == m.round) { neuf.vu = now; return; }
  if (!m.vib && m.per == VERSION) return;
  quitNeuf();
  lit = false; busy = true;
  neuf.lot = m.round; neuf.taille = taille; neuf.vu = now; neuf.nb = (taille + BLOC - 1) / BLOC;
  neuf.ou = esp_ota_get_next_update_partition(nullptr);
  neuf.a = (uint8_t*)malloc(neuf.nb / 8 + 1);
  blocs = xQueueCreate(32, sizeof(Bloc));
  if (!neuf.ou || !taille || taille > neuf.ou->size || !neuf.a || !blocs) { neuf.etat = RATE; return; }
  effaceNeuf();
}
void neufLoop() {
  if (!neuf.etat) return;
  const uint32_t now = millis();
  const uint8_t avant = neuf.etat;
  lastUse = now; busy = true;
  if (neuf.etat != REPART && now - neuf.vu > 12000) { quitNeuf(); return; }   // plus de nouvelles du maître : on garde son programme
  if (neuf.etat == EFFACE) {   // 64 Ko à la fois, pour rester à l'écoute
    if (esp_partition_erase_range(neuf.ou, neuf.efface, 65536) != ESP_OK) neuf.etat = RATE;
    else if ((neuf.efface += 65536) >= neuf.taille) neuf.etat = RECOIT;
  }
  Bloc b;
  while (blocs && xQueueReceive(blocs, &b, 0)) {
    if (neuf.etat != RECOIT || b.lot != neuf.lot || b.n >= neuf.nb || has(neuf.a, b.n)) continue;
    neuf.vu = now;
    if (esp_partition_write(neuf.ou, (uint32_t)b.n * BLOC, b.d, BLOC) != ESP_OK) { neuf.etat = RATE; break; }
    neuf.a[b.n >> 3] |= 1 << (b.n & 7); neuf.recus++;
  }
  while (neuf.premier < neuf.nb && has(neuf.a, neuf.premier)) neuf.premier++;
  if (neuf.etat == RECOIT && neuf.recus == neuf.nb) {
    if (imageOk(neuf.ou)) neuf.etat = PRET; else if (++neuf.essais < 2) effaceNeuf(); else neuf.etat = RATE;
    neuf.vu = millis();
  }
  if (neuf.etat != avant || !neuf.dit || now - neuf.dit >= (neuf.etat == REPART ? 120u : 300u + uid() % 64)) {
    neuf.dit = stamp();
    Msg m = make(RECU);
    m.round = neuf.lot; m.fx = neuf.etat; m.ms = neuf.recus; m.per = neuf.premier; memcpy(m.chief, chief, 6);
    if (neuf.etat == RECOIT) for (uint8_t i = 0; i < 128 && neuf.premier + i < neuf.nb; i++) if (!has(neuf.a, neuf.premier + i)) m.near[i >> 3] |= 1 << (i & 7);
    sendTo(BCAST, m);
  }
  if (neuf.etat != avant || now - neuf.peint >= 400) {   // la couronne se remplit de bleu ; rouge : raté ; verte : il redémarre
    neuf.peint = now; showUntil = 0;
    if (neuf.etat == RATE) color(255, 0, 0); else if (neuf.etat == REPART) color(0, 255, 0);
    else animate(0, 120, 255, JAUGE, 1 + (NUM_LEDS - 1) * neuf.recus / neuf.nb, 0);
  }
}

// ---- Partie "maître" : liste des pods ----
struct Pod { uint8_t mac[6]; uint32_t seen; uint16_t mv; int8_t near[MAX_PODS]; uint8_t faults, version, late, dumb, charge, vite; uint32_t hitAt, dumbAt, napAt; Fiche f; uint16_t dits, redits; uint8_t reprises; bool coupe; uint8_t seuil, table, tape; };   // coupe : son courant a coupé, il est reparti de zéro ; dits, redits : ordres envoyés, et répétés ; late : sans réponse de suite ; dumb : ratés de suite, depuis dumbAt ; napAt : dernières nouvelles d'un pod endormi sur le chargeur
Pod pods[MAX_PODS];
uint8_t nPods = 0;
String ssid = "Coup d'Pod", pass = "tasdupod";
int8_t between(uint8_t a, uint8_t b) {   // signal entre deux pods, moyenne des deux sens
  int8_t x = a ? pods[a].near[b] : near[b], y = b ? pods[b].near[a] : near[a];
  return x && y ? (x + y) / 2 : x ? x : y;
}
uint8_t health(uint8_t i) {   // ce qui ne va pas sur ce pod (bits de Pb)
  uint8_t h = pods[i].faults;
  if (pods[i].version != VERSION) h |= PROGRAMME;
  if (pods[i].coupe && pods[i].f.up < 10) h |= COUPURE;   // oublié après 10 minutes sans nouvelle coupure
  if (pods[i].late >= 3 || (i && near[i] && near[i] < -82)) h |= SIGNAL;
  if (pods[i].dumb >= 6) for (uint8_t k = 0; k < nPods; k++) if (k != i && pods[k].hitAt > pods[i].dumbAt) { h |= MUET; break; }   // les autres sont tapés, pas lui
  return h;
}
bool napping(uint8_t i) { return i && i < nPods && pods[i].napAt && millis() - pods[i].napAt < 3 * SIESTE_MS + 5000; }
bool online(uint8_t i) { return i == 0 || (i < nPods && pods[i].seen && millis() - pods[i].seen < OFFLINE_MS); }
void savePods() {   // les numéros restent les mêmes après une coupure
  uint8_t b[MAX_PODS * 6];
  for (uint8_t i = 1; i < nPods; i++) memcpy(b + (i - 1) * 6, pods[i].mac, 6);
  if (nPods > 1) prefs.putBytes("macs", b, (nPods - 1) * 6); else prefs.remove("macs");
}

// ---- Partie "maître" : les jeux ----
enum Mode : uint8_t { REFLEXE, LEURRE, DUEL, MEMOIRE, SURVIE, PARCOURS, ETEINS, MAINS, BOMBES, DEPART, COULEUR, TERRITOIRE, PINGPONG, DEGAINE, RELAIS, MECHE, MODES };
constexpr uint8_t MIN_PODS[MODES] = {1, 2, 2, 3, 1, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 1};
enum Col : uint8_t { NOIR, BLANC, ROUGE, VERT, BLEU, ORANGE, VIOLET, JAUNE, VEILLEUSE, COLS };
constexpr uint8_t RGB[COLS][3] = {{0, 0, 0}, {255, 255, 255}, {255, 0, 0}, {0, 255, 0}, {0, 120, 255}, {255, 90, 0}, {170, 0, 255}, {255, 190, 0}, {26, 30, 36}};
constexpr uint8_t VIVES[5] = {ROUGE, VERT, BLEU, JAUNE, VIOLET}, NETTES[4] = {ROUGE, BLEU, JAUNE, BLANC};   // NETTES : celles qu'un daltonien distingue
uint8_t vert() { return cfg.dalto ? BLANC : VERT; }
enum Role : uint8_t { LIBRE, BON, PIEGE, ATTENTE, ARME };   // PIEGE : ne pas taper ; ATTENTE : pas encore ; ARME : allumé sans limite

struct Slot { uint8_t role, lane, col, fx; uint16_t round, prev, lim; uint32_t at; };   // prev : signal d'attente remplacé
struct Lane { int8_t last; bool busy; uint32_t at; };   // une suite de pods par joueur
struct Game {
  bool run, played, rnd, far, cut, waveKo, sans, record;   // cut : la mèche raccourcit à chaque fois ; sans : lancé sans téléphone
  uint8_t mode, fx, col, lives, level, tick, phase, target, side, pts;   // side : joueur attendu (0 bleu, 1 orange)
  uint16_t gap, timeout, dur, per, lim, round, miss, bad, best, waves, bestWave, nt;
  uint16_t hits[2], own[2];
  uint32_t start, end, sum, next, waveAt, at;   // at : date donnée par le téléphone
  uint8_t niv;
  uint16_t branches;   // les pods qui jouent même en charge
  uint8_t j[2];        // qui joue : 0 personne, sinon le numéro dans joueurs ; à deux, le bleu puis l'orange
  bool use[MAX_PODS];
  uint8_t camp[MAX_PODS];
  Slot s[MAX_PODS];
  Lane lane[2];
  uint16_t podHits[MAX_PODS], times[240];
  uint32_t podSum[MAX_PODS];
  uint8_t seq[64], len, pos;
} G = {};
struct { uint8_t col; uint32_t until; } shown[MAX_PODS] = {};   // pour la page : signaux en cours

bool turns(uint8_t m) { return m == PINGPONG || m == DEGAINE || m == RELAIS; }   // par camp, ou chacun son tour
bool timed(uint8_t m) { return m != MEMOIRE && m != SURVIE && m != BOMBES && !turns(m); }
uint8_t team(uint8_t side) { return side ? ORANGE : BLEU; }
bool ready(uint8_t i) { return i < nPods && G.use[i] && online(i) && (!pods[i].charge || G.branches >> i & 1); }   // branché en pleine partie : il se met de côté
uint16_t nextGap() { return G.gap + (G.rnd ? random(G.gap + 1) : 0); }
bool majOn();
struct { Msg m; uint32_t at; uint16_t pause; uint8_t reste; } ordre[MAX_PODS] = {};   // le dernier ordre donné à chaque pod, répété tant qu'il n'a pas dit « bien reçu »
void command(uint8_t id, const Msg& m) {
  if (majOn() && (m.type == LIGHT || m.type == SHOW)) return;
  if (id == 0) { podCommand(m); return; }
  if (m.type == LIGHT || m.type == SHOW || m.type == OFF || m.type == EXAM) {
    if (pods[id].dits > 9999) { pods[id].dits /= 2; pods[id].redits /= 2; }
    pods[id].dits++;
    ordre[id] = {m, millis(), 25, (uint8_t)(pods[id].version > ACCORD ? 7 : 0)};
  }
  sendTo(pods[id].mac, m);
}
void insiste(uint32_t now) {   // 25 ms, 25, 50, 100, 200… : vite d'abord, puis sans saturer la radio pour un pod parti trop loin
  for (uint8_t i = 1; i < nPods; i++) {
    auto& o = ordre[i];
    if (!o.reste || depuis(o.at, now) < o.pause) continue;
    o.at = now; if (--o.reste < 6) o.pause = min(o.pause * 2, 400);
    pods[i].redits++;
    if (o.reste == 6 || !o.reste) note(N_REPETE, i, o.m.type, !o.reste);   // premier rappel, puis abandon
    sendTo(pods[i].mac, o.m);
  }
}
Msg paint(Type t, uint8_t col, uint8_t fx, uint16_t per, uint16_t ms) {
  Msg m = make(t);
  m.r = RGB[col][0]; m.g = RGB[col][1]; m.b = RGB[col][2]; m.fx = fx; m.per = per; m.ms = ms;
  return m;
}
// La force qu'il faut pour compter, en 62,5 mg comme le capteur : la même partout (légère, normale, forte, choisie sur la page), ou une par pod, mesurée par le test de la table.
constexpr uint8_t SEUIL_MIN = 24, SEUIL_USINE = 40, SEUIL_MAX = 200;
uint8_t seuil = SEUIL_USINE;   // 0 : celle du test
bool surTable = false;         // ce choix-là reste après une coupure
enum Cale : uint8_t { T_NON, T_TABLE, T_TAPES, T_FINI };
struct {   // le test : qui le passe, et ce que le coup en cours a donné. fen : début du coup ; pics : force sentie par chacun, en mg ; dec : ceux que ça a déclenchés
  uint8_t etat, coups, calmes; uint16_t qui, dec, pics[MAX_PODS]; uint32_t vu, fen;
  struct { uint8_t seuil, table, tape, n, rate; } p[MAX_PODS];   // table : le plus fort venu d'ailleurs ; tape : la plus légère des vraies ; n : combien ; rate : trop faibles
} cale = {};
bool caleOn() { return cale.etat == T_TABLE || cale.etat == T_TAPES; }
bool testFait() { for (uint8_t i = 0; i < nPods; i++) if (pods[i].seuil) return true; return false; }
uint8_t force(uint8_t id) {
  if (caleOn() && cale.qui >> id & 1) return cale.p[id].seuil;
  if (seuil) return seuil;
  if (pods[id].seuil) return pods[id].seuil;
  uint16_t s = 0, n = 0;       // arrivé après le test : comme les autres, en moyenne
  for (uint8_t i = 0; i < nPods; i++) if (pods[i].seuil) { s += pods[i].seuil; n++; }
  return n ? s / n : SEUIL_USINE;
}
uint16_t numero() { if (!++G.round) G.round = 1; return G.round; }   // chaque ordre a le sien
Msg eteins() { Msg m = make(OFF); m.round = numero(); return m; }
void light(uint8_t id, uint8_t role, uint8_t lane, uint8_t col, uint16_t lim, uint8_t fx) {
  Msg m = paint(LIGHT, col, fx, G.per, lim);
  m.thresh = force(id);
  m.round = numero();
  uint16_t prev = G.s[id].role == ATTENTE ? G.s[id].round : 0;
  G.s[id] = {role, lane, col, fx, G.round, prev, lim, millis()};
  note(N_ALLUME, id, col | role << 8, min<uint16_t>(lim, 32767));
  command(id, m);
}
void show(uint8_t id, uint8_t col, uint16_t ms, uint8_t fx = FIXE, uint16_t per = 400, bool vib = false) {
  Msg m = paint(SHOW, col, fx, per, ms);
  m.vib = vib; m.thresh = force(id); m.round = numero();
  shown[id] = {col, millis() + ms};
  command(id, m);
}
void showAll(uint8_t col, uint16_t ms, uint8_t fx = FIXE, uint16_t per = 400) {
  for (uint8_t i = 0; i < nPods; i++) if (ready(i)) show(i, col, ms, fx, per);
}
void drop(uint8_t id) { if (G.s[id].role) { G.s[id].role = LIBRE; command(id, eteins()); } }
void dropAll() { for (uint8_t i = 0; i < nPods; i++) drop(i); }
uint8_t active() { uint8_t n = 0; for (uint8_t i = 0; i < nPods; i++) n += G.s[i].role != LIBRE; return n; }
int8_t pick(int8_t avoid, int8_t camp = -1) {
  int8_t c[MAX_PODS]; uint8_t n = 0; bool avoidFree = false;
  for (uint8_t i = 0; i < nPods; i++) {
    if (!ready(i) || G.s[i].role || (camp >= 0 && G.camp[i] != camp)) continue;
    if (i == avoid) avoidFree = true; else c[n++] = i;
  }
  if (!n) return avoidFree ? avoid : -1;
  int8_t a = c[random(n)], b = c[random(n)];
  return G.far && avoid >= 0 && between(avoid, b) < between(avoid, a) ? b : a;   // « fais-moi courir » : le plus loin de deux tirages
}
void countOwners() {
  G.own[0] = G.own[1] = 0;
  for (uint8_t i = 0; i < nPods; i++) if (G.s[i].role == ARME) G.own[G.s[i].lane]++;
}
// Journal : le pod maître garde les parties, même si le téléphone change ou s'éteint.
struct __attribute__((packed)) Run { uint32_t at; uint8_t mode, info, miss, bad; uint16_t score, avg, best, hits, dur, el; };   // info : pods (5 bits), niveau (2), abandon (1) ; les 4 bits du haut de dur et de el : premier et second joueur
constexpr uint16_t RUNS = 240, BLOCK = 16;   // on n'écrit que le bloc de 16 parties qui change
struct Totals { uint32_t n, hits, secs; uint16_t games[MODES]; uint32_t pod[MAX_PODS]; };
Run runs[RUNS];
Totals tot = {};
constexpr uint8_t JOUEURS = 15;
struct Joueur { char nom[25]; uint8_t c; } joueurs[JOUEURS] = {};   // gardés par le maître : tous les téléphones ont la même liste
uint32_t coupsJ[JOUEURS] = {};               // les touches de chacun depuis toujours : son niveau
uint8_t listeV = 0;                          // change avec la liste : les téléphones la relisent
bool versus(uint8_t m) { return m == DUEL || (m >= TERRITOIRE && m <= DEGAINE); }
uint16_t points() { return G.mode == MEMOIRE ? G.level : G.mode == ETEINS || G.mode == MAINS ? G.waves : G.hits[0] + G.hits[1]; }
bool record(uint8_t mode, uint8_t info, uint16_t dur, uint16_t score) {   // mieux que toutes les parties gardées avec les mêmes réglages
  uint16_t best = 0;
  for (uint16_t i = 0; i < min<uint32_t>(tot.n, RUNS); i++) if (runs[i].mode == mode && runs[i].info == info && (runs[i].dur & 4095) == dur) best = max<uint16_t>(best, runs[i].score);
  return best && score > best;
}
uint32_t heure(uint32_t t = 0) {   // l'heure du téléphone : la puce la garde, même endormie. 0 : on ne sait pas
  if (t > DATE_SURE) {
    const uint32_t av = time(nullptr);
    if (av < DATE_SURE) for (uint32_t i = ennuisAvant; i < ennuis.n; i++) { Note& e = ennuis.d[i % ENNUIS]; if (e.t < DATE_SURE) { e.t += t - av; ennuiNeuf = true; } }
    timeval v = {}; v.tv_sec = t; settimeofday(&v, nullptr);
  }
  uint32_t now = time(nullptr);
  return now > 1700000000 ? now : 0;
}
void saveRun(uint16_t k) { char key[6]; snprintf(key, sizeof key, "j%u", k / BLOCK); prefs.putBytes(key, runs + k / BLOCK * BLOCK, BLOCK * sizeof(Run)); }
void logGame(bool quit) {
  uint32_t hits = 0; uint8_t n = 0;
  for (uint8_t i = 0; i < MAX_PODS; i++) { hits += G.podHits[i]; n += G.use[i]; }
  if (!hits) return;   // personne n'a joué
  const uint16_t* two = G.mode == DUEL ? G.hits : G.own;
  uint32_t all = G.hits[0] + G.hits[1], secs = (G.end - G.start) / 1000;
  bool wave = G.mode == ETEINS || G.mode == MAINS;
  Run r = {};
  r.at = G.at; r.mode = G.mode; r.info = n | G.niv << 5 | quit << 7;
  r.miss = min<uint16_t>(G.miss, 255); r.bad = min<uint16_t>(G.bad, 255);
  r.score = versus(G.mode) ? min<uint16_t>(two[0], 255) << 8 | min<uint16_t>(two[1], 255) : points();
  r.avg = G.mode == MEMOIRE || G.mode == TERRITOIRE || !all ? 0 : G.sum / all;
  r.best = wave ? G.bestWave : G.best; r.hits = min<uint32_t>(hits, 65535);
  r.dur = timed(G.mode) ? G.dur : 0; r.el = min<uint32_t>(secs, 4095) | G.j[1] << 12;
  G.record = !quit && !versus(G.mode) && record(r.mode, r.info, r.dur, r.score);
  r.dur |= G.j[0] << 12;
  uint16_t k = tot.n++ % RUNS;
  runs[k] = r;
  tot.hits += hits; tot.secs += secs; tot.games[G.mode]++;
  for (uint8_t i = 0; i < MAX_PODS; i++) tot.pod[i] += G.podHits[i];
  saveRun(k); prefs.putBytes("tot", &tot, sizeof tot);
  if (!G.j[0] && !G.j[1]) return;
  const bool deux = versus(G.mode) || G.mode == RELAIS;
  for (uint8_t c = 0; c < 2; c++) if (G.j[c]) coupsJ[G.j[c] - 1] += deux ? G.hits[c] : c ? 0 : hits;
  prefs.putBytes("coups", coupsJ, sizeof coupsJ);
}
void loadRuns() {
  prefs.getBytes("joueurs", joueurs, sizeof joueurs);
  prefs.getBytes("tot", &tot, sizeof tot);
  prefs.getBytes("coups", coupsJ, sizeof coupsJ);
  char key[6];
  for (uint16_t b = 0; b < RUNS / BLOCK; b++) { snprintf(key, sizeof key, "j%u", b); prefs.getBytes(key, runs + b * BLOCK, BLOCK * sizeof(Run)); }
}
void clearRuns() {
  tot = {}; memset(runs, 0, sizeof runs); prefs.remove("tot");
  memset(coupsJ, 0, sizeof coupsJ); prefs.remove("coups");
  char key[6];
  for (uint16_t b = 0; b < RUNS / BLOCK; b++) { snprintf(key, sizeof key, "j%u", b); prefs.remove(key); }
}
void oublieJoueur(uint8_t id) {   // ses parties restent, sans son nom : celui qui prendra sa place ne doit pas en hériter
  for (uint16_t b = 0; b < RUNS; b += BLOCK) {
    bool change = false;
    for (uint16_t i = b; i < b + BLOCK; i++) {
      if (runs[i].dur >> 12 == id) { runs[i].dur &= 4095; change = true; }
      if (runs[i].el >> 12 == id) { runs[i].el &= 4095; change = true; }
    }
    if (change) saveRun(b);
  }
  for (uint8_t& j : G.j) if (j == id) j = 0;
  joueurs[id - 1] = {}; coupsJ[id - 1] = 0;
  prefs.putBytes("coups", coupsJ, sizeof coupsJ);
}
uint32_t scoreAt = 0;   // partie lancée sans téléphone : quand montrer les points
void stopGame(bool quit = false) {
  bool log = G.run && (int32_t)(millis() - G.start) > 0;
  if (G.run) note(N_FINIE, quit, G.hits[0] + G.hits[1], G.miss);
  G.run = false; G.end = millis();
  for (uint8_t i = 0; i < nPods; i++) { G.s[i].role = LIBRE; if (G.use[i]) command(i, eteins()); }
  if (log) logGame(quit);
  if (G.sans && !quit) scoreAt = (millis() + 2600) | 1;
}
void finish(uint8_t col) { stopGame(); showAll(col, 1800, TOURNE, 600); }   // fin de partie : les pods tournent
void finishDuel(uint16_t a, uint16_t b) { finish(a > b ? BLEU : b > a ? ORANGE : BLANC); }
void endLane(uint8_t l) {
  for (uint8_t i = 0; i < nPods; i++) if (G.s[i].role && G.s[i].lane == l) drop(i);
  G.lane[l].busy = false;
  G.lane[l].at = millis() + nextGap();
}
void endWave() {   // tous les pods de la vague sont éteints
  if (active() || !G.lane[0].busy) return;
  uint16_t t = min<uint32_t>(millis() - G.waveAt, 65535);
  if (!G.waveKo) { G.waves++; if (!G.bestWave || t < G.bestWave) G.bestWave = t; }
  endLane(0);
}
void count(uint8_t id, uint8_t lane, uint16_t ms) {
  G.hits[lane]++; G.sum += ms; G.podHits[id]++; G.podSum[id] += ms;
  if (!G.best || ms < G.best) G.best = ms;
  if (G.nt < 240) G.times[G.nt++] = ms;
}
void point(uint8_t side) {   // Ping-pong et Dégaine : un point, puis on relance
  G.phase = 0;
  endLane(0);
  if (++G.own[side] >= G.pts) { finish(team(side)); return; }
  for (uint8_t i = 0; i < nPods; i++) if (ready(i) && G.camp[i] == side) show(i, team(side), 500);
  G.lane[0].at += 1000;
}
void tooSoon(uint8_t id) {   // pod rouge, ou tapé avant le vert
  G.bad++;
  if (G.mode == DEGAINE) point(G.camp[id] ^ 1); else endLane(G.s[id].lane);
}
void onArmed(uint8_t id) {
  Slot& s = G.s[id];
  if (G.mode == TERRITOIRE) {
    uint8_t l = s.lane ^ 1;
    G.hits[l]++; G.podHits[id]++;
    light(id, ARME, l, team(l), 0, G.fx);
    return;
  }
  s.role = LIBRE;
  if (id != G.seq[G.pos]) {   // mémoire : on montre le bon pod
    uint8_t good = G.seq[G.pos];
    G.bad++; stopGame();
    show(id, ROUGE, 1500, FIXE, 400, true); show(good, VERT, 2500, CLIGNOTE, 500);
    return;
  }
  G.hits[0]++; G.podHits[id]++;
  G.next = millis() + max<uint16_t>(G.timeout, 2000);
  if (++G.pos < G.len) { light(id, ARME, 0, VEILLEUSE, 0, FIXE); return; }
  G.level = G.len;
  dropAll(); showAll(VERT, 350);
  G.phase = 0; G.next = millis() + 1200;
}
void onHit(uint8_t id, uint16_t ms) {
  Slot& s = G.s[id];
  pods[id].dumb = 0; pods[id].hitAt = millis();
  uint8_t lane = s.lane;
  if (s.role == ARME) { onArmed(id); return; }
  if (s.role == PIEGE || s.role == ATTENTE) { tooSoon(id); return; }
  s.role = LIBRE;
  if (turns(G.mode)) {
    uint8_t side = G.mode == DEGAINE ? G.camp[id] : G.side;
    count(id, side, ms);
    if (G.mode == DEGAINE) {   // on attend un instant l'autre joueur : c'est le temps de réaction qui départage, pas la radio
      if (!G.phase) { G.phase = 1; G.target = side; G.lim = ms; G.next = millis() + 120; } else point(ms < G.lim ? side : G.target);
      return;
    }
    G.side ^= 1;
    G.lim = max<uint16_t>(450, G.lim * 94UL / 100);
    endLane(0);
    return;
  }
  count(id, lane, ms);
  if (G.mode == ETEINS || G.mode == MAINS) { endWave(); return; }
  if (G.mode == BOMBES) return;
  if (G.mode == SURVIE) G.lim = max<uint16_t>(450, G.lim * 94UL / 100);
  if (G.mode == MECHE && G.cut) G.lim = max<uint16_t>(800, G.lim * 95UL / 100);
  if (G.mode == PARCOURS && (G.len ? G.phase : id == G.target)) G.waves++;
  endLane(lane);
}
void onMiss(uint8_t id) {
  Slot& s = G.s[id];
  bool trap = s.role != BON;
  s.role = LIBRE;
  if (trap) return;
  if (!pods[id].dumb) pods[id].dumbAt = millis();
  if (pods[id].dumb < 255) pods[id].dumb++;
  G.miss++;
  if (G.mode == ETEINS || G.mode == MAINS) { G.waveKo = true; endWave(); return; }
  if (G.mode == PINGPONG) { G.lim = G.timeout; point(G.camp[id] ^ 1); return; }
  if (G.mode == RELAIS) G.side ^= 1;
  if (G.mode == MECHE) { G.lim = G.timeout; show(id, ROUGE, 700, CLIGNOTE, 350, true); }   // elle a brûlé jusqu'au bout : on repart avec une mèche entière
  if (G.mode == SURVIE || G.mode == BOMBES || G.mode == RELAIS) {
    if (!--G.lives) { finish(ROUGE); return; }
    show(id, ROUGE, 700, CLIGNOTE, 350, true);
  }
  if (G.mode != BOMBES) endLane(s.lane);
}
// Contrôle : tous les pods s'allument en blanc, chacun passe au vert et vibre quand sa tape arrive.
struct { uint32_t until; uint16_t todo, ok; } check = {};
enum : uint8_t { FERME, OUVERT, SCORE };
struct { uint8_t etat, pod, jeu; uint32_t at; } menu = {};   // jouer sans téléphone : le pod qui montre le choix, puis les points
void endCheck() {   // plus rien à montrer hors partie : contrôle, choix du jeu, points, test de la table
  scoreAt = 0;
  if (caleOn()) for (uint8_t i = 0; i < nPods; i++) if (cale.qui >> i & 1) { G.s[i].role = LIBRE; shown[i].until = millis(); command(i, eteins()); }
  cale.etat = T_NON;
  if (check.until || menu.etat) { check.until = 0; menu.etat = FERME; dropAll(); }
}
void startCheck() {
  if (majOn()) return;
  endCheck();
  G.per = 1600;
  check = {(millis() + 60000) | 1, 0, 0};
  for (uint8_t i = 0; i < nPods; i++) if (online(i)) { check.todo |= 1 << i; light(i, ARME, 0, BLANC, 0, RESPIRE); }
}
void showHealth() {   // la couleur dit le problème, le nombre de LED dit la pile
  for (uint8_t i = 0; i < nPods; i++) if (online(i)) {
    uint8_t h = health(i), bar = gauge(pods[i].mv);
    if (h & (CAPTEUR | PROGRAMME | MUET)) show(i, ROUGE, 15000, CLIGNOTE, 700);
    else if (h & (SIGNAL | COUPURE | PLANTAGE)) show(i, VIOLET, 15000, CLIGNOTE, 700);
    else show(i, h & PILE ? ORANGE : VERT, 15000, pods[i].charge == 1 ? CHARGE : JAUGE, pods[i].charge == 2 ? NUM_LEDS : bar);
  }
}
void showColors() {   // une couleur par pod, la même que sur la page ; à partir du 8e, elles clignotent
  constexpr uint8_t C[7] = {ROUGE, VERT, BLEU, JAUNE, VIOLET, ORANGE, BLANC};
  for (uint8_t i = 0; i < nPods; i++) if (online(i)) show(i, C[i % 7], 20000, i < 7 ? FIXE : CLIGNOTE, 700);
}
// Jouer sans téléphone : trois tapes rapides sur un pod éteint, et sa couronne montre un jeu, un trait par numéro.
// Une tape : le suivant. Plus de tape pendant 3 s : c'est parti. À la fin, le même pod montre les points ; une tape, et on choisit la suite.
struct Sans { uint8_t mode, col, fx, dur; uint16_t to; };   // les réglages du niveau « normal » de la page
constexpr Sans SANS[] = {{REFLEXE, VERT, FIXE, 30, 3000}, {MECHE, JAUNE, DECOMPTE, 30, 3000}, {LEURRE, ROUGE, FIXE, 30, 3000}, {SURVIE, VIOLET, SABLIER, 0, 3000},
                         {MEMOIRE, BLEU, FIXE, 0, 3900}, {BOMBES, ORANGE, BOMBE, 0, 5100}, {DUEL, BLEU, FIXE, 30, 3000}, {TERRITOIRE, BLEU, FIXE, 30, 3000}};
constexpr uint8_t NSANS = sizeof SANS / sizeof SANS[0];     // après eux, un dernier choix, blanc : tout éteindre
constexpr uint16_t CHOIX_MS = 3000, POINTS_MS = 20000;
bool plays(uint8_t i) { return online(i) && (!pods[i].charge || cfg.branche) && !(pods[i].faults & CAPTEUR); }
bool enough(uint8_t jeu) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < nPods; i++) n += plays(i);
  return jeu == NSANS || n >= MIN_PODS[SANS[jeu].mode];
}
// ---- Le test de la table ----
// Un coup sur la table, ou sur un pod voisin, secoue aussi les autres. On mesure donc sur place ce que la table transmet, puis ce que donnent de vraies tapes, et chaque pod se règle entre les deux.
// 1, la table : les pods respirent en bleu, sensibles au moindre coup. Celui qu'un coup déclenche passe à l'orange et monte son seuil. Trois coups de suite sans orange : on sait ce qu'elle transmet.
// 2, les tapes : ils respirent en blanc, trois tapes chacun. Le plus secoué est celui qu'on a tapé ; les autres n'ont senti que la table, et montent encore si ça les a déclenchés. Fini : vert.
// C'est le capteur lui-même qui juge, déclenché ou pas : les mesures qu'on lui lit, 800 par seconde, ratent le sommet des chocs les plus secs.
constexpr uint8_t COUPS = 5, CALMES = 3, FOIS = 3;
constexpr int32_t FENETRE = 300, ATTENTE_MS = 60000;   // un même coup, le temps que tous les pods l'aient raconté ; plus personne ne tape : on arrête
uint8_t en62(uint16_t mg) { return min((mg * 2 + 124) / 125, 255); }
void appelle(uint8_t i) {   // ce que ce pod montre pendant le test
  if (cale.etat == T_TAPES && cale.p[i].n < FOIS) light(i, ARME, 0, BLANC, 0, RESPIRE);
  else show(i, cale.etat == T_TABLE ? BLEU : VERT, 60000, cale.etat == T_TABLE ? RESPIRE : FIXE, 1600);
}
bool debutCale() {
  endCheck();
  cale = {};
  for (uint8_t i = 0; i < nPods; i++) if (plays(i) && (!i || pods[i].version > ACCORD)) cale.qui |= 1 << i;
  if (!cale.qui) return false;
  cale.etat = T_TABLE; cale.vu = millis(); G.per = 1600;
  for (uint8_t i = 0; i < nPods; i++) if (cale.qui >> i & 1) { cale.p[i].seuil = SEUIL_MIN; appelle(i); }
  return true;
}
void auxTapes() {
  cale.etat = T_TAPES; cale.vu = millis(); cale.fen = cale.dec = 0; memset(cale.pics, 0, sizeof cale.pics);
  for (uint8_t i = 0; i < nPods; i++) if (cale.qui >> i & 1) appelle(i);
}
struct __attribute__((packed)) Force { uint8_t mac[6], seuil, table, tape; };
void saveForces() {   // avec l'adresse de chaque pod : les numéros peuvent changer
  Force f[MAX_PODS];
  for (uint8_t i = 0; i < nPods; i++) { memcpy(f[i].mac, pods[i].mac, 6); f[i].seuil = pods[i].seuil; f[i].table = pods[i].table; f[i].tape = pods[i].tape; }
  prefs.putBytes("forces", f, nPods * sizeof(Force)); prefs.putBool("table", surTable);
}
void loadForces() {
  Force f[MAX_PODS];
  const size_t n = prefs.getBytes("forces", f, sizeof f) / sizeof(Force);
  for (size_t k = 0; k < n && k < MAX_PODS; k++) for (uint8_t i = 0; i < nPods; i++) if (!memcmp(f[k].mac, pods[i].mac, 6)) { pods[i].seuil = f[k].seuil; pods[i].table = f[k].table; pods[i].tape = f[k].tape; }
  surTable = prefs.getBool("table", false) && testFait();
  if (surTable) seuil = 0;
}
bool serre(uint8_t f, uint8_t tape) { return tape && f * 10 > tape * 7; }   // la table le secoue presque autant qu'une vraie tape : aucun réglage ne sera bon
void finCale() {   // à égale distance des deux, en proportion : 2 g pour la table et 8 g pour la tape donnent 4 g. Pas plus de deux fois ce que donne la table : inutile, et les petites mains comptent aussi
  for (uint8_t i = 0; i < nPods; i++) {
    auto& p = cale.p[i];
    G.s[i].role = LIBRE;
    if (!(cale.qui >> i & 1)) { pods[i].seuil = pods[i].table = pods[i].tape = 0; continue; }   // absent : ce qu'il savait d'une autre table ne sert plus
    const int bas = max<int>(p.seuil, p.table * 5 / 4), haut = p.tape * 7 / 10;
    const int f = !p.tape ? max<int>(bas, SEUIL_USINE) : bas > haut ? min<int>(bas, p.tape) : min(min(haut, bas * 8 / 5), (int)sqrtf(bas * p.tape));
    pods[i].seuil = p.seuil = constrain(f, SEUIL_MIN, SEUIL_MAX); pods[i].table = p.table; pods[i].tape = p.tape;
    note(N_FORCE, i, p.seuil, p.table | p.tape << 8);
  }
  cale.etat = T_FINI; cale.fen = 0;
  seuil = 0; surTable = true; saveForces();
  for (uint8_t i = 0; i < nPods; i++) if (cale.qui >> i & 1) { const bool mal = serre(pods[i].seuil, pods[i].tape); show(i, mal ? ORANGE : VERT, 4000, mal ? CLIGNOTE : FIXE, 500, true); }
}
void senti(uint8_t i, uint16_t mg, uint8_t sort) {   // un pod raconte un choc ; sort : voir suisChocs
  if (!caleOn() || !(cale.qui >> i & 1) || sort == 2) return;
  if (!cale.fen) cale.fen = millis() | 1;
  cale.pics[i] = max(cale.pics[i], mg);
  if (sort != 4) cale.dec |= 1 << i;
}
void juge() {   // le coup est fini : ce qu'il nous apprend
  const uint16_t dec = cale.dec;
  int8_t v = -1;   // celui qu'on a tapé
  bool perdu = false, orange = false;
  for (uint8_t i = 0; i < nPods; i++) {
    if (dec >> i & 1 && !cale.pics[i]) perdu = true;   // sa mesure s'est perdue en route : on ne sait pas qui a été tapé, ce coup ne compte pas
    if (cale.etat == T_TAPES && cale.pics[i] && (v < 0 || cale.pics[i] > cale.pics[v])) v = i;
  }
  for (uint8_t i = 0; i < nPods && !perdu; i++) if (cale.pics[i]) {
    auto& p = cale.p[i];
    const uint8_t f = en62(cale.pics[i]);
    const bool d = dec >> i & 1;
    if (i == v) {
      if (!d) { if (p.rate < 255) p.rate++; }
      else if (p.n < FOIS) { p.n++; if (!p.tape || f < p.tape) p.tape = f; }
      continue;
    }
    p.table = max(p.table, f);
    if (d && p.seuil < SEUIL_MAX) { p.seuil = min(max(p.seuil, f) * 5 / 4 + 1, (int)SEUIL_MAX); orange = true; }
  }
  cale.fen = cale.dec = 0; cale.vu = millis(); memset(cale.pics, 0, sizeof cale.pics);
  if (cale.etat == T_TABLE) {
    if (cale.coups < 255) cale.coups++;
    cale.calmes = orange ? 0 : cale.calmes + 1;
    for (uint8_t i = 0; i < nPods; i++) if (dec >> i & 1) show(i, ORANGE, 3500);   // une demi-seconde : caleLoop lui rend sa couleur
    if (cale.coups >= COUPS && cale.calmes >= CALMES) auxTapes();
    return;
  }
  bool reste = false;
  for (uint8_t i = 0; i < nPods; i++) if (cale.qui >> i & 1) { if (dec >> i & 1) appelle(i); reste |= online(i) && cale.p[i].n < FOIS; }
  if (!reste) finCale();
}
void caleLoop(uint32_t now) {
  if (!caleOn()) return;
  lastUse = now;
  if (cale.fen) { if (depuis(cale.fen, now) >= FENETRE) juge(); return; }
  if (depuis(cale.vu, now) > ATTENTE_MS) { endCheck(); return; }
  for (uint8_t i = 0; i < nPods; i++) if (cale.qui >> i & 1 && !G.s[i].role && (int32_t)(shown[i].until - now) < 3000) appelle(i);
}
void showMenu() {
  bool off = menu.jeu == NSANS;
  G.per = off ? 2400 : menu.jeu + 1;
  menu.etat = OUVERT; menu.at = lastUse = millis();
  light(menu.pod, ARME, 0, off ? BLANC : SANS[menu.jeu].col, 0, off ? RESPIRE : TRAITS);
}
void nextMenu() { do menu.jeu = (menu.jeu + 1) % (NSANS + 1); while (!enough(menu.jeu)); }
void openMenu(uint8_t id) {
  if (G.run || check.until || caleOn() || menu.etat == OUVERT || pods[id].charge || byeAt || (G.played && millis() - G.end < 3000)) return;   // juste après une partie : des tapes en trop
  endCheck();
  menu.pod = id;
  if (menu.jeu == NSANS || !enough(menu.jeu)) menu.jeu = 0;
  showMenu();
}
void showScore() {
  if (!online(menu.pod)) menu.pod = 0;
  if (G.record) {   // nouveau record : un arc-en-ciel d'abord
    G.record = false; scoreAt = (millis() + 2100) | 1;
    show(menu.pod, NOIR, 2000, ARC); shown[menu.pod].col = COLS;
    return;
  }
  int a = points(), b = 0;
  bool two = versus(G.mode);
  if (two) {
    const uint16_t* s = G.mode == DUEL ? G.hits : G.own;
    int cut = max(0, (s[0] + s[1] - (NUM_LEDS - 2) + 1) / 2);   // trop de points pour la couronne : on garde l'écart
    a = constrain(s[0] - cut, 0, NUM_LEDS - 2); b = constrain(s[1] - cut, 0, NUM_LEDS - 2);
  }
  if (!a && !b) return;
  G.per = a | b << 8;
  menu.etat = SCORE; menu.at = millis();
  light(menu.pod, ARME, 0, SANS[menu.jeu].col, POINTS_MS, two ? MATCH : a > NUM_LEDS ? ARC : POINTS);   // plus de 46 : la couronne déborde, arc-en-ciel
}
void fromPod(uint8_t id, const Msg& m) {
  Slot& s = G.s[id];
  pods[id].late = 0;
  note(m.type == HIT ? N_TAPE : m.type == MISS ? N_RATE : N_MENU, id, min<uint16_t>(m.ms, 32767));
  if (m.type == CHOIX) { if (!majOn()) openMenu(id); return; }
  if (menu.etat) {
    if (id != menu.pod || !s.role || m.round != s.round) return;
    s.role = LIBRE;
    if (m.type != HIT) { endCheck(); return; }
    if (menu.etat == OUVERT) nextMenu();
    showMenu();
    return;
  }
  if (caleOn()) {
    if (m.type == HIT && s.role && m.round == s.round) { s.role = LIBRE; cale.dec |= 1 << id; if (!cale.fen) cale.fen = millis() | 1; }   // sa force arrive juste après, dans une note
    return;
  }
  if (check.until) {
    if (m.type != HIT || !s.role || m.round != s.round) return;
    s.role = LIBRE; check.ok |= 1 << id; pods[id].dumb = 0;
    show(id, VERT, 2500, FIXE, 400, true);
    if (check.ok == check.todo) check.until = 0;
    return;
  }
  if (!G.run || !s.role) return;
  if (m.round != s.round) {   // faux départ parti juste avant que le pod passe au vert
    if (m.type == HIT && s.role == BON && s.prev && m.round == s.prev) tooSoon(id);
    return;
  }
  if (m.type == HIT) onHit(id, m.ms); else onMiss(id);
}

void spawn(uint8_t l) {   // un nouveau pod à taper
  Lane& L = G.lane[l];
  uint32_t now = millis();
  if (G.mode == COULEUR && !G.phase) {   // annonce : tous les pods montrent la couleur à trouver
    G.target = cfg.dalto ? NETTES[random(4)] : VIVES[random(5)];
    showAll(G.target, 800);
    G.phase = 1; L.at = now + 1100;
    return;
  }
  int8_t p = -1;
  if (G.mode == PARCOURS && G.len) {   // tracé sur la page ; phase : c'est le dernier du tour
    G.phase = 0;
    for (uint8_t k = 0; k < G.len && p < 0; k++) { uint8_t i = G.seq[G.pos]; if (++G.pos == G.len) { G.pos = 0; G.phase = 1; } if (ready(i)) p = i; }
  } else if (G.mode == PARCOURS) {
    for (uint8_t k = 1; k <= nPods && p < 0; k++) { uint8_t i = (L.last + k) % nPods; if (ready(i)) p = i; }
    for (uint8_t i = 0; i < nPods; i++) if (ready(i)) G.target = i;   // dernier pod du tour
  } else p = pick(L.last, G.mode == PINGPONG ? G.side : G.mode == DEGAINE ? 0 : -1);
  if (p < 0) return;
  L.last = p; L.busy = true;
  switch (G.mode) {
    case LEURRE: {
      light(p, BON, l, vert(), G.timeout, G.fx);
      int8_t d = pick(-1);
      if (d >= 0) light(d, PIEGE, l, ROUGE, G.timeout, G.fx);
      break;
    }
    case DUEL: light(p, BON, l, team(l), G.timeout, G.fx); break;
    case PINGPONG: case RELAIS: light(p, BON, l, team(G.side), G.lim, G.fx); break;
    case SURVIE: light(p, BON, l, G.col, G.lim, G.fx); break;
    case MECHE: light(p, BON, l, ORANGE, G.lim, G.fx); break;
    case DEPART: case DEGAINE:
      light(p, ATTENTE, l, ROUGE, 0, FIXE);
      if (G.mode == DEGAINE) { int8_t q = pick(-1, 1); if (q >= 0) light(q, ATTENTE, l, ROUGE, 0, FIXE); }
      G.next = now + random(1200, 4500);
      break;
    case COULEUR: {
      light(p, BON, l, G.target, G.timeout, G.fx);
      const uint8_t nc = cfg.dalto ? 4 : 5;
      uint8_t n = 0, from = random(nc);
      for (uint8_t k = 0; k < nc && n < 3; k++) {
        uint8_t c = cfg.dalto ? NETTES[(from + k) % nc] : VIVES[(from + k) % nc];
        int8_t d = c == G.target ? -1 : pick(-1);
        if (d >= 0) { light(d, PIEGE, l, c, G.timeout, G.fx); n++; }
      }
      G.phase = 0;
      break;
    }
    default: light(p, BON, l, G.col, G.timeout, G.fx);
  }
}
void memoryLoop(uint32_t now) {
  if ((int32_t)(now - G.next) < 0) return;
  uint16_t step = max(380, 720 - 20 * G.len);
  if (G.phase == 0) {   // un pod de plus dans la suite
    int8_t p = G.len < 64 ? pick(G.len ? G.seq[G.len - 1] : -1) : -1;
    if (p < 0) { finish(VERT); return; }
    G.seq[G.len++] = p; G.pos = 0; G.phase = 1;
  } else if (G.phase == 1 && G.pos < G.len) {   // on la montre
    uint8_t p = G.seq[G.pos++];
    show(p, VIVES[p % 5], step * 2 / 3);
    G.next = now + step;
  } else if (G.phase == 1) {   // à toi
    for (uint8_t i = 0; i < nPods; i++) if (ready(i)) light(i, ARME, 0, VEILLEUSE, 0, FIXE);
    G.pos = 0; G.phase = 2; G.next = now + max<uint16_t>(G.timeout, 2000);
  } else { G.miss++; finish(ROUGE); }
}
void waveLoop(uint32_t now) {
  if (G.lane[0].busy || (int32_t)(now - G.lane[0].at) < 0) return;
  G.waveAt = now; G.waveKo = false;
  uint8_t n = 0;
  for (int8_t p; n < (G.mode == MAINS ? 2 : MAX_PODS) && (p = pick(-1)) >= 0; n++) light(p, BON, 0, G.col, G.timeout, G.fx);
  G.lane[0].busy = n;
}
void bombLoop(uint32_t now) {   // une bombe de plus toutes les 6 désamorcées
  uint8_t used = 0;
  for (uint8_t i = 0; i < nPods; i++) used += ready(i);
  if ((int32_t)(now - G.lane[0].at) < 0 || active() >= min(1 + G.hits[0] / 6, max(1, used - 1))) return;
  int8_t p = pick(G.lane[0].last);
  if (p < 0) return;
  light(p, BON, 0, ORANGE, G.timeout, BOMBE);
  G.lane[0].last = p; G.lane[0].at = now + nextGap();
}
void gameLoop() {
  if (!G.run) return;
  uint32_t now = millis();
  int32_t before = G.start - now;
  if (before > 0) {   // 3, 2, 1
    uint8_t k = (before - 1) / 1000 + 1;
    if (k == G.tick) return;
    G.tick = k;
    if (G.mode == PINGPONG || G.mode == DEGAINE) { for (uint8_t i = 0; i < nPods; i++) if (ready(i)) show(i, team(G.camp[i]), 600); }   // chacun voit son camp
    else showAll(BLANC, 250);
    return;
  }
  if (timed(G.mode) && depuis(G.start, now) >= (int32_t)(G.dur * 1000UL)) {
    countOwners();
    if (G.mode == DUEL) finishDuel(G.hits[0], G.hits[1]);
    else if (G.mode == TERRITOIRE) finishDuel(G.own[0], G.own[1]);
    else finish(VERT);
    return;
  }
  for (uint8_t i = 0; i < nPods && G.run; i++) {   // pod muet (éteint, hors de portée) : on passe au suivant
    Slot& s = G.s[i];
    if (s.role && s.lim && depuis(s.at, now) > s.lim + 500) { if (pods[i].late < 255) pods[i].late++; command(i, eteins()); onMiss(i); }
  }
  if (!G.run) return;
  switch (G.mode) {
    case MEMOIRE: memoryLoop(now); break;
    case ETEINS: case MAINS: waveLoop(now); break;
    case BOMBES: bombLoop(now); break;
    case TERRITOIRE:
      if (G.phase) break;
      G.phase = 1;
      for (uint8_t i = 0, k = random(2); i < nPods; i++) if (ready(i)) { light(i, ARME, k, team(k), 0, G.fx); k ^= 1; }
      break;
    default:
      if (G.mode == DEGAINE && G.phase) { if ((int32_t)(now - G.next) >= 0) point(G.target); break; }
      for (uint8_t l = 0; l < (G.mode == DUEL ? 2 : 1); l++) {
        if (!G.lane[l].busy) { if ((int32_t)(now - G.lane[l].at) >= 0) spawn(l); }
        else if ((G.mode == DEPART || G.mode == DEGAINE) && (int32_t)(now - G.next) >= 0)
          for (uint8_t i = 0; i < nPods; i++) if (G.s[i].role == ATTENTE) light(i, BON, l, vert(), G.timeout, FIXE);
      }
  }
}

// ---- Partie "maître" : nouveau programme pour toute l'équipe. Les pods d'abord, le maître en dernier. ----
enum Tour : uint8_t { CALME, ARRIVE, ECOUTE, PREPARE, ENVOIE, BASCULE, FINI };
constexpr uint8_t RADIO = 9;               // première version qui sait recevoir un programme par radio
struct { uint8_t etat, v, res[MAX_PODS]; bool fichier, ko; uint16_t lot, nb, cur, reste, der, recus[MAX_PODS]; uint32_t taille, at, neufAt, blocAt, vu[MAX_PODS], mieux[MAX_PODS]; const esp_partition_t* ou; uint8_t* a; } maj = {};   // a : les blocs à envoyer ; ko : le maître n'a pas pu changer
bool majOn() { return maj.etat && maj.etat != FINI; }
bool enCours(uint8_t i) { return maj.res[i] >= EFFACE && maj.res[i] <= PRET; }
void sayNeuf(uint8_t fx) {
  Msg m = make(NEUF);
  m.round = maj.lot; m.ms = maj.taille; m.mv = maj.taille >> 16; m.per = maj.v; m.fx = fx; m.vib = maj.fichier;
  sendTo(BCAST, m);
}
void endMaj(uint8_t etat) {
  uint16_t rates = 0;
  for (uint8_t i = 1; i < nPods; i++) if (maj.res[i] == RATE || maj.res[i] == PERDU || maj.res[i] == VIEUX) rates |= 1 << i;
  if (etat == FINI) note(N_MAJ, 0, maj.v, rates);
  free(maj.a); maj.a = nullptr;
  maj.etat = etat; maj.at = millis();
  showUntil = 0; color(0, 0, 0);
}
void startMaj(bool fichier, uint32_t taille, uint8_t v) {   // fichier : celui qu'on vient de recevoir, pour tout le monde ; sinon notre propre programme, pour les pods en retard
  uint16_t lot = maj.lot;
  maj = {};
  maj.lot = lot ? lot + 1 : random(1, 60000);
  if (!maj.lot) maj.lot = 1;
  maj.fichier = fichier; maj.taille = (taille + 3) & ~3u; maj.v = v; maj.at = millis();
  maj.ou = fichier ? esp_ota_get_next_update_partition(nullptr) : esp_ota_get_running_partition();
  maj.etat = ECOUTE;   // pendant l'arrivée du fichier, on n'entendait plus les pods : on leur laisse le temps de se montrer
}
void hearRecu(uint8_t i, const Msg& m) {
  if (m.round != maj.lot || maj.etat < PREPARE || maj.etat > BASCULE || m.fx < EFFACE || m.fx > RATE) return;
  if (maj.etat == BASCULE && !enCours(i)) return;
  uint32_t now = millis();
  maj.vu[i] = now;
  if (m.fx != maj.res[i] || m.ms != maj.recus[i]) maj.mieux[i] = now;
  maj.res[i] = m.fx; maj.recus[i] = m.ms;
  if (m.fx != RECOIT || maj.etat != ENVOIE) return;
  for (uint8_t k = 0; k < 128; k++) {
    uint32_t n = m.per + k;
    if (n >= maj.nb) break;
    if (!(m.near[k >> 3] >> (k & 7) & 1) || has(maj.a, n)) continue;
    if (maj.reste && n <= maj.der && maj.der - n < 24) continue;   // il vient de partir, le pod ne l'avait pas encore compté
    maj.a[n >> 3] |= 1 << (n & 7); maj.reste++;
  }
}
void majLoop() {
  if (!majOn()) return;
  uint32_t now = millis();
  lastUse = now;
  if (maj.etat == ARRIVE) return;
  if (maj.etat == ECOUTE) {
    if (now - maj.at < 3500) return;
    bool un = false;
    for (uint8_t i = 1; i < nPods; i++) {
      maj.res[i] = !online(i) ? ABSENT : pods[i].version < RADIO ? VIEUX : !maj.fichier && pods[i].version == VERSION ? RIEN : EFFACE;
      un |= maj.res[i] == EFFACE; maj.vu[i] = maj.mieux[i] = now;
    }
    maj.nb = (maj.taille + BLOC - 1) / BLOC;
    maj.a = (uint8_t*)malloc(maj.nb / 8 + 1);
    maj.etat = un && maj.a ? PREPARE : BASCULE;
    if (maj.a) { memset(maj.a, 0, maj.nb / 8 + 1); for (uint16_t n = 0; n < maj.nb; n++) maj.a[n >> 3] |= 1 << (n & 7); }
    maj.reste = maj.nb; maj.at = now;
  }
  if (now - maj.neufAt >= (maj.etat == BASCULE ? 100u : 500u)) {
    maj.neufAt = now; sayNeuf(maj.etat == BASCULE ? 2 : 1);
    showUntil = 0; animate(0, 120, 255, JAUGE, maj.etat == PREPARE ? 1 : NUM_LEDS - (NUM_LEDS - 1) * maj.reste / maj.nb, 0);
  }
  bool efface = false, attend = false;
  for (uint8_t i = 1; i < nPods; i++) {
    if (enCours(i) && (now - maj.vu[i] > 10000 || (maj.res[i] != PRET && now - maj.mieux[i] > 40000))) maj.res[i] = PERDU;   // éteint ou trop loin : on n'attend pas pour les autres
    efface |= maj.res[i] == EFFACE; attend |= enCours(i) && maj.res[i] != PRET;
  }
  if (maj.etat == PREPARE && (!efface || now - maj.at > 15000)) { maj.etat = ENVOIE; for (uint32_t& d : maj.mieux) d = now; }
  if (maj.etat == ENVOIE) {
    if (maj.reste && now - maj.blocAt >= 4) {   // la page du téléphone garde de la place sur le canal
      while (!has(maj.a, maj.cur)) if (++maj.cur >= maj.nb) maj.cur = 0;
      Bloc b = {MAGIC_BLOC, maj.lot, maj.cur, {}};
      uint32_t de = (uint32_t)maj.cur * BLOC;
      if (esp_partition_read(maj.ou, de, b.d, min<uint32_t>(BLOC, maj.ou->size - de)) == ESP_OK && esp_now_send(BCAST, (const uint8_t*)&b, sizeof b) == ESP_OK) {
        maj.a[maj.cur >> 3] &= ~(1 << (maj.cur & 7)); maj.reste--; maj.der = maj.cur; maj.blocAt = now;
      }   // file radio pleine : on réessaie au tour suivant
    }
    if (!attend) { maj.etat = BASCULE; maj.at = now; }
  }
  if (maj.etat == BASCULE) {
    bool reste = false;
    for (uint8_t i = 1; i < nPods; i++) reste |= enCours(i);
    if (reste && now - maj.at < 5000) return;
    for (uint8_t i = 1; i < nPods; i++) if (enCours(i)) maj.res[i] = PERDU;
    bool ko = maj.fichier && esp_ota_set_boot_partition(maj.ou) != ESP_OK;
    endMaj(FINI);
    maj.ko = ko;
    if (maj.fichier && !ko) { color(0, 255, 0); rebootAt = (now + 2500) | 1; }   // le temps que la page lise la fin
  }
}

// ---- Partie "maître" : radio et page ----
uint32_t otherAt = 0;   // un autre jeu de pods est allumé tout près
struct { Examen r; uint32_t at; } exams[MAX_PODS] = {};   // la dernière visite médicale de chacun ; at : quand elle a commencé
Plantage crashs[MAX_PODS] = {};                          // le dernier plantage de chacun
void recoisExamen(uint8_t i, const Examen& e) { if (exams[i].r.fin && !memcmp(&exams[i].r, &e, sizeof e)) return; exams[i].r = e; note(N_VISITE, i, avis(e), e.secousse); }
void recoisPlantage(uint8_t i, const Plantage& c, bool ancien) { if (memcmp(&crashs[i], &c, sizeof c)) { crashs[i] = c; if (!ancien) note(N_PLANTE, i, c.raison, c.version); } }
struct { uint8_t id; uint32_t until, at, vus; uint16_t num, ms; } ping = {};   // essai de liaison : dix allers-retours par seconde avec un pod ; vus : un bit par essai, le plus récent en bas
void pingLoop(uint32_t now) {
  if (!ping.until) return;
  if ((int32_t)(now - ping.until) >= 0 || ping.id >= nPods) { ping.until = 0; return; }
  if (now - ping.at < 100) return;
  ping.at = now; ping.num++; ping.vus <<= 1;
  Msg m = make(PING); m.round = ping.num; m.ms = now;
  sendTo(pods[ping.id].mac, m);
}
void hearPing(uint8_t i, const Msg& m) {
  uint16_t age = ping.num - m.round, ms = (uint16_t)millis() - m.ms;
  if (!ping.until || i != ping.id || age > 20) return;
  ping.vus |= 1UL << age;
  ping.ms = ping.ms ? (ping.ms * 7 + ms * 16) / 8 : ms * 16;   // en seizièmes de ms, lissé
}
uint8_t liaison() { uint8_t n = 0, sur = min<uint16_t>(ping.num ? ping.num - 1 : 0, 20); for (uint8_t k = 1; k <= sur; k++) n += ping.vus >> k & 1; return sur ? 100 * n / sur : 0; }   // le dernier parti n'est pas encore revenu
bool occupe() { return G.run || majOn() || caleOn(); }   // pas le moment de jouer sans téléphone, ni de clignoter pour sa pile
void masterRx(const Packet& p) {
  if (p.m.type == MAITRE) {
    otherAt = stamp();
    // Dix tapes de trop sur un pod dont le maître dormait : dès que celui-ci revient, il reprend sa place. Sauf si on a déjà nos propres pods, ou un téléphone.
    if (nPods == 1 && !G.run && !menu.etat && !rebootAt && !memcmp(p.mac, ancien, 6) && !WiFi.softAPgetStationNum()) { prefs.putBool("master", false); rebootAt = (millis() + 300) | 1; }
    return;
  }
  uint8_t i = 1;
  while (i < nPods && memcmp(pods[i].mac, p.mac, 6)) i++;
  if (p.m.type == WATT) {
    hearCharge(p.m, true);
    if (i < nPods) { pods[i].mv = p.m.mv; pods[i].charge = p.m.bright; pods[i].vite = p.m.r; pods[i].napAt = p.m.fx ? stamp() : 0; if (p.m.fx) pods[i].seen = 0; }
    return;
  }
  if (p.m.type == RECU) { if (i < nPods) { pods[i].seen = stamp(); hearRecu(i, p.m); } return; }
  if (p.m.type == HELLO) {
    if (!noChief(p.m.chief) && memcmp(p.m.chief, chief, 6)) { otherAt = stamp(); return; }   // il obéit à un autre maître
    if (i == nPods) {
      if (nPods == MAX_PODS) return;
      pods[i] = {}; exams[i] = {}; crashs[i] = {};   // rien de celui qui avait ce numéro avant lui
      memcpy(pods[i].mac, p.mac, 6);
      addPeer(p.mac);
      nPods++;
      savePods();
    }
    if (p.m.per < pods[i].f.up) {   // il repart de zéro
      const bool courant = p.m.g == ESP_RST_POWERON, ici = pods[i].seen && depuis(pods[i].seen, millis()) < (int32_t)OFFLINE_MS;
      pods[i].coupe = courant && ici;   // il marchait il y a un instant : un faux contact. Absent depuis plus longtemps : on l'a débranché exprès
      if (courant ? ici : p.m.g != ESP_RST_SW && p.m.g != ESP_RST_DEEPSLEEP) note(N_COUPE, i, p.m.g, min<uint16_t>(pods[i].f.up, 32767));
    }
    if (p.m.b != pods[i].reprises && p.m.b) note(N_CAPTEUR, i, p.m.b);
    pods[i].seen = stamp(); pods[i].mv = p.m.mv; pods[i].faults = p.m.vib; pods[i].version = p.m.thresh; pods[i].charge = p.m.bright; pods[i].f = {p.m.r, p.m.g, p.m.ms, p.m.per}; pods[i].reprises = p.m.b;
    memcpy(pods[i].near, p.m.near, MAX_PODS);
    hear(i, p.rssi);
    Msg w = make(WELCOME);
    w.round = G.s[i].role ? G.s[i].round : 0; w.fx = occupe(); w.thresh = VERSION; w.per = force(i);
    w.vib = caleOn() || (canalAt && depuis(canalAt, millis()) < 5000);   // le test de la table, ou quelqu'un qui écoute en direct
    w.id = i; w.bright = cfg.bright; w.motor = cfg.motor; w.power = cfg.power; w.sleepMin = cfg.sleepMin;
    sendTo(p.mac, w);
    Slot& s = G.s[i];   // il a redémarré en pleine partie, ou tout s'est perdu : on le rallume, avec le temps qui lui restait
    const uint32_t age = millis() - s.at;
    if (s.role && p.m.round != s.round && !ordre[i].reste) {
      if (!s.lim) { if (age > (pods[i].version > ACCORD ? 700u : 1500u) && (G.run || pods[i].version > ACCORD)) light(i, s.role, s.lane, s.col, 0, s.fx); }
      else if (pods[i].version > ACCORD && age > 700 && age + 400 < s.lim) light(i, s.role, s.lane, s.col, s.lim - age, s.fx);
    }
  } else if (i == nPods) return;
  else if (p.m.type == VU) {
    pods[i].seen = stamp();
    if (ordre[i].m.round != p.m.round || !ordre[i].reste) return;
    ordre[i].reste = 0;
    if (p.m.fx == LIGHT && G.s[i].round == p.m.round) G.s[i].at = millis();   // il vient seulement de s'allumer : son temps commence maintenant
  } else if (p.m.type == PING) hearPing(i, p.m);
  else if (p.m.type == NOTE) {
    if (p.m.fx == N_CHOC) { note(N_CHOC, i, p.m.ms, p.m.mv); senti(i, p.m.ms, p.m.mv); }
    if (p.m.fx == N_PLANTE) { Plantage c = {p.m.thresh, p.m.vib, p.m.r, (char)p.m.g, p.m.round | (uint32_t)p.m.per << 16, {}}; memcpy(c.a, (const uint8_t*)&p.m + offsetof(Msg, chief), sizeof c.a); recoisPlantage(i, c, p.m.ms); }
  } else if (p.m.type == EXAM) {
    pods[i].seen = stamp();
    Msg v = make(VU); v.round = p.m.round; v.fx = EXAM; sendTo(p.mac, v);
    Examen e; memcpy(&e, (const uint8_t*)&p.m + offsetof(Msg, chief), sizeof e); recoisExamen(i, e);
  }
  else if (p.m.type == HIT || p.m.type == MISS || p.m.type == CHOIX) {
    pods[i].seen = stamp();
    if (pods[i].version > ACCORD) { Msg v = make(VU); v.round = p.m.round; v.fx = p.m.type; sendTo(p.mac, v); }
    fromPod(i, p.m);
  }
}
constexpr char TEXTE[] = "text/plain; charset=utf-8", JSON[] = "application/json";
void vide(String& s) { const String poubelle(std::move(s)); }   // rend la mémoire. « s = "" » ou une chaîne neuve ne la rendent pas : la bibliothèque garde la place pour la prochaine fois. Oublié ici le 27/12/2026, le maître finissait à 5 Ko libres
struct { String args; bool direct; } dem;   // la demande en cours : ses réglages (a=1&b=2) ; direct : c'est le flux en direct qui la fait
struct { int code; const char* type; const char* plus; String texte; const uint8_t* fixe; size_t taille; } rep;   // sa réponse ; fixe : un fichier rangé dans le programme ; plus : en-têtes en plus
String param(const char* n) {   // un réglage de la demande, décodé
  const size_t k = strlen(n);
  for (const char* p = dem.args.c_str(); *p;) {
    if (!strncmp(p, n, k) && p[k] == '=') {
      String v;
      for (p += k + 1; *p && *p != '&'; p++) {
        if (*p == '%' && isxdigit((uint8_t)p[1]) && isxdigit((uint8_t)p[2])) { const char h[3] = {p[1], p[2], 0}; v += (char)strtol(h, nullptr, 16); p += 2; }
        else v += *p == '+' ? ' ' : *p;
      }
      return v;
    }
    while (*p && *p != '&') p++;
    if (*p) p++;
  }
  return String();
}
long arg(const char* n, long lo, long hi) { return constrain(param(n).toInt(), lo, hi); }
void answer(int code, const char* text) { rep.code = code; rep.type = TEXTE; rep.texte = text; }
void json(String&& s) { rep.type = JSON; rep.texte = std::move(s); }   // déplacée, pas recopiée : les statistiques de 240 parties font 12 Ko
bool plain(const String& s) {   // caractères simples : pas de guillemet ni d'accent
  for (size_t i = 0; i < s.length(); i++) if (s[i] < 32 || s[i] > 126 || s[i] == '"' || s[i] == '\\') return false;
  return true;
}
struct { uint16_t la, use; uint8_t pb[MAX_PODS], charge[MAX_PODS]; uint8_t tels; uint32_t at, minute, partie, ecrit; } vu = {1};   // ce que la boîte noire a déjà noté
void noireLoop(uint32_t now) {
  if (depuis(vu.at, now) < 250) return;
  vu.at = now;
  ecouteChocs(caleOn() || (canalAt && depuis(canalAt, now) < 5000));
  const bool minute = depuis(vu.minute, now) >= 60000;
  if (minute) { vu.minute = now; note(N_MEMOIRE, 0, ESP.getFreeHeap() / 1024, ESP.getMinFreeHeap() / 1024); }
  if (G.run && G.start != vu.partie) {
    uint8_t n = 0;
    vu.partie = G.start;
    for (uint8_t i = 0; i < nPods; i++) n += G.use[i];
    note(N_PARTIE, n, G.mode, timed(G.mode) ? G.dur : 0); note(N_REGLAGE, seuil, G.timeout, G.gap);
  }
  for (uint8_t i = 0; i < nPods; i++) {
    const uint16_t bit = 1 << i;
    const bool la = online(i);
    if (la != !!(vu.la & bit)) {
      vu.la ^= bit;
      if (la) note(N_REVENU, i, pods[i].version, near[i]); else if (!napping(i)) note(G.run && G.use[i] ? N_PERDU : N_PARTI, i, pods[i].mv, min<uint16_t>(pods[i].f.up, 32767));
    }
    if (!la || !pods[i].version) continue;   // le maître ne se connaît lui-même qu'au bout d'une seconde
    const uint8_t h = health(i), neuf = h & ~vu.pb[i], fini = vu.pb[i] & ~h;
    if (neuf & ~SIGNAL) note(N_PANNE, i, neuf & ~SIGNAL, pods[i].mv);
    if (fini & ~SIGNAL) note(N_GUERI, i, fini & ~SIGNAL, pods[i].mv);
    vu.pb[i] = h;
    if (pods[i].charge != vu.charge[i]) note(N_PRISE, i, vu.charge[i] = pods[i].charge, pods[i].mv);
    if (minute) note(N_PILE, i, pods[i].mv, pods[i].f.temp - 40);
  }
  const uint8_t tels = WiFi.softAPgetStationNum();
  if (tels != vu.tels) note(N_TELS, 0, vu.tels = tels);
  if (ennuiNeuf && !G.run && !majOn() && (!vu.ecrit || depuis(vu.ecrit, now) > 20000)) { ennuiNeuf = false; vu.ecrit = now | 1; prefs.putBytes("noire", &ennuis, sizeof ennuis); }   // hors partie : écrire peut prendre un instant
}
void sendNoire() {   // k : à partir de quelle note ; sans k : tout, avec les ennuis et les plantages. b : quelqu'un écoute en direct. vide : on efface
  static Note l[PAQUET];
  static decltype(ennuis) e;
  const String p = param("k");
  const bool tout = !p.length();
  uint32_t n, k, h;
  Plantage c[MAX_PODS];
  size_t libres;
  {
    Verrou v;
    lastUse = millis();
    if (arg("b", 0, 1)) canalAt = stamp();
    if (arg("vide", 0, 1) && !G.run) { nNotes = ennuisAvant = 0; ennuis = {}; ennuiNeuf = false; crash = {}; memset(crashs, 0, sizeof crashs); prefs.remove("noire"); prefs.remove("crash"); }
    heure(strtoul(param("t").c_str(), nullptr, 10));
    n = nNotes; h = heure(); k = tout ? 0 : strtoul(p.c_str(), nullptr, 10);
    if (k > n) k = 0;   // le maître est reparti de zéro depuis
    k = max<uint32_t>(k, n > NOTES ? n - NOTES : 0);
    for (uint32_t i = k; i < n && i < k + PAQUET; i++) l[i - k] = notes[i % NOTES];
    if (tout) { e = ennuis; memcpy(c, crashs, sizeof c); libres = prefs.freeEntries(); }
  }
  const uint32_t m = min<uint32_t>(n - k, PAQUET);
  char b[110];
  String s;
  s.reserve(260 + m * 30 + (tout ? 2400 : 0));
  snprintf(b, sizeof b, "{\"v\":%u,\"nai\":%ld,\"h\":%lu,\"ms\":%lu,\"n\":%lu,\"k\":%lu", VERSION, naissance, (unsigned long)h, (unsigned long)millis(), (unsigned long)n, (unsigned long)k);
  s = b;
  if (tout) {
    char elf[9] = "";
    esp_app_get_elf_sha256(elf, sizeof elf);
    snprintf(b, sizeof b, ",\"elf\":\"%s\",\"flash\":%u,\"g\":[", elf, (unsigned)libres);
    s += b;
    for (uint32_t i = e.n > ENNUIS ? e.n - ENNUIS : 0, d = i; i < e.n; i++) { const Note& x = e.d[i % ENNUIS]; snprintf(b, sizeof b, "%s[%lu,%u,%u,%d,%d]", i > d ? "," : "", (unsigned long)x.t, x.quoi, x.pod, x.a, x.b); s += b; }
    s += "],\"pl\":[";
    bool un = false;
    for (uint8_t i = 0; i < MAX_PODS; i++) if (c[i].raison) {
      snprintf(b, sizeof b, "%s[%u,%u,%u,%u,\"%c\",\"%08lx\"", un ? "," : "", i, c[i].version, c[i].raison, c[i].cause, isalnum((uint8_t)c[i].tache) ? c[i].tache : '?', (unsigned long)c[i].elf);
      s += b; un = true;
      for (uint32_t a : c[i].a) { snprintf(b, sizeof b, ",\"%08lx\"", (unsigned long)a); s += b; }
      s += "]";
    }
    s += "]";
  }
  s += ",\"l\":[";
  for (uint32_t i = 0; i < m; i++) { snprintf(b, sizeof b, "%s[%lu,%u,%u,%d,%d]", i ? "," : "", (unsigned long)l[i].t, l[i].quoi, l[i].pod, l[i].a, l[i].b); s += b; }
  s += "]}"; json(std::move(s));
}
std::atomic<uint32_t> taillePg{0}, webVu{0};   // taille de notre programme ; dernier signe de vie du serveur web. atomic : écrits par une tâche, lus par l'autre, sans la clé
void sendCarte() {   // la fiche de chaque carte, et celle du maître en détail
  auto kv = [](const char* k, long v) { return String(",\"") + k + "\":" + v; };
  lastUse = millis();
  String s = "{\"date\":\"" __DATE__ "\",\"puce\":\"" + String(ESP.getChipModel()) + "\"";
  s.reserve(2600);
  s += kv("rev", ESP.getChipRevision()) + kv("mhz", ESP.getCpuFreqMHz()) + kv("flash", ESP.getFlashChipSize()) + kv("prog", taillePg.load()) + kv("place", ESP.getFreeSketchSpace()) + kv("ram", ESP.getFreeHeap()) + kv("min", ESP.getMinFreeHeap()) + kv("tot", ESP.getHeapSize()) +
    kv("s", millis() / 1000) + kv("canal", CHANNEL) + kv("tels", WiFi.softAPgetStationNum()) + kv("retard", retard) + kv("pileweb", uxTaskGetStackHighWaterMark(nullptr)) + kv("piejeu", uxTaskGetStackHighWaterMark(jeuTache)) + ",\"pods\":[";
  for (uint8_t i = 0; i < nPods; i++) {
    const uint8_t* m = i ? pods[i].mac : chief;
    char mac[18];
    snprintf(mac, sizeof mac, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    s += String(i ? ",{" : "{") + "\"mac\":\"" + mac + "\"" + kv("v", pods[i].version) + kv("t", pods[i].f.temp ? pods[i].f.temp - 40 : -99) + kv("why", pods[i].f.why) + kv("ram", pods[i].f.ram) + kv("up", pods[i].f.up) + kv("rd", pods[i].dits ? 1000L * pods[i].redits / pods[i].dits : 0) + kv("rep", pods[i].reprises);
    s += kv("th", force(i));   // ce qu'il faut pour compter, et ce que le test de la table a mesuré
    if (pods[i].seuil) s += String(",\"ta\":[") + pods[i].seuil + "," + pods[i].table + "," + pods[i].tape + "]";
    const Examen& e = exams[i].r;   // la visite médicale : 1 en cours, 2 finie, 3 pas de réponse
    if (e.fin) s += String(",\"ex\":[2,") + avis(e) + "," + e.id + "," + e.x + "," + e.y + "," + e.z + "," + e.bruit + "," + e.secousse + "," + e.pile + "," + e.led + "," + e.vib + "," + e.broches + "]";
    else if (exams[i].at) s += depuis(exams[i].at, millis()) < 5000 ? ",\"ex\":[1]" : ",\"ex\":[3]";
    s += "}";
  }
  s += "]}"; json(std::move(s));
}
void sendState() {
  uint32_t now = millis(), hits = G.mode == MEMOIRE || G.mode == TERRITOIRE ? 0 : G.hits[0] + G.hits[1];
  lastUse = now;   // une page ouverte garde le maître éveillé
  if (G.run && G.mode == TERRITOIRE) countOwners();
  int32_t before = G.run ? G.start - now : 0;
  uint32_t el = !G.played || before > 0 ? 0 : ((G.run ? now : G.end) - G.start) / 1000;
  auto kv = [](const char* k, long v) { return String(",\"") + k + "\":" + v; };
  String s = "{\"run\":" + String(G.run ? "true" : "false") + ",\"played\":" + (G.played ? "true" : "false");
  s.reserve(3600);
  s += kv("em", G.played ? (int32_t)((G.run ? now : G.end) - G.start) : 0) + kv("j1", G.j[0]) + kv("j2", G.j[1]) + kv("jv", listeV) + kv("da", cfg.dalto) + kv("nai", naissance) + kv("why", fiche.why) + (ping.until ? kv("lid", ping.id) + kv("lq", liaison()) + kv("lt", ping.ms) + kv("ln", ping.num) : String());   // em : temps de jeu en ms, négatif pendant le compte à rebours ; nai : change à chaque démarrage
  s += kv("menu", menu.etat == OUVERT ? menu.jeu + 1 : 0) + kv("gid", G.start) + kv("mode", G.mode) + kv("pre", before > 0 ? (before - 1) / 1000 + 1 : 0) + kv("dur", timed(G.mode) ? G.dur : 0) + kv("el", el);
  s += kv("a", G.hits[0]) + kv("b", G.hits[1]) + kv("oa", G.own[0]) + kv("ob", G.own[1]) + kv("miss", G.miss) + kv("bad", G.bad);
  s += kv("avg", hits ? G.sum / hits : 0) + kv("best", G.best) + kv("lives", G.lives) + kv("level", G.level) + kv("waves", G.waves) + kv("bw", G.bestWave) + kv("ph", G.phase) + kv("side", G.side) + kv("pts", G.pts) + kv("lim", G.lim) + kv("per", G.per);
  uint16_t from = dem.direct ? max(0, G.nt - 12) : arg("k", 0, 240);   // en direct, les derniers temps seulement : la page demande le reste s'il lui en manque
  s += kv("k", from) + ",\"t\":[";
  for (uint16_t i = from; i < G.nt; i++) s += String(i > from ? "," : "") + G.times[i];
  wifi_sta_list_t tel = {};
  esp_wifi_ap_get_sta_list(&tel);
  int8_t rssi = 0;
  for (int i = 0; i < tel.num; i++) if (!rssi || tel.sta[i].rssi > rssi) rssi = tel.sta[i].rssi;
  s += "]" + kv("ctl", check.until ? check.todo : 0) + kv("tel", rssi) + kv("lum", cfg.bright) + kv("vib", cfg.motor) + kv("pow", cfg.power) + kv("veille", cfg.sleepMin) + kv("chj", cfg.branche) + kv("tb", !testFait() ? 0 : surTable ? 2 : 1) + kv("autre", otherAt && (int32_t)(now - otherAt) < 5000) + (maj.etat ? kv("maj", maj.etat) + kv("mn", maj.v) + kv("mf", maj.fichier) + kv("mko", maj.ko) : String()) + ",\"ssid\":\"" + ssid + "\"";
  if (cale.etat) {   // le test de la table : pour chaque pod qui le passe, ses tapes, sa force, le plus fort venu de la table, la plus légère des tapes, les trop faibles
    s += ",\"cal\":{\"e\":" + String(cale.etat) + kv("c", cale.coups) + kv("k", cale.calmes) + kv("b", cale.fen != 0) + ",\"p\":[";
    for (uint8_t i = 0; i < nPods; i++) { const auto& p = cale.p[i]; s += i ? "," : ""; if (cale.qui >> i & 1) s += String("[") + p.n + "," + p.seuil + "," + p.table + "," + p.tape + "," + p.rate + "]"; else s += "0"; }
    s += "]}";
  }
  s += ",\"pods\":[";
  for (uint8_t i = 0; i < nPods; i++) {
    Slot& p = G.s[i];
    bool sig = !p.role && (int32_t)(shown[i].until - now) > 0;
    s += String(i ? ",{" : "{") + "\"id\":" + i + ",\"on\":" + (online(i) ? "true" : "false") + kv("mv", pods[i].mv) + kv("ch", online(i) || napping(i) ? pods[i].charge : 0) + kv("v", pods[i].vite) + kv("z", !online(i) && napping(i)) + kv("rssi", near[i]) + kv("use", G.use[i]) + kv("camp", G.camp[i]) +
      kv("c", p.role ? p.col : sig ? shown[i].col : 0) + kv("f", p.role ? p.fx : 0) + kv("l", p.role ? p.lim : 0) + kv("e", p.role ? now - p.at : 0) +
      kv("pb", online(i) ? health(i) : 0) + kv("ok", check.ok >> i & 1) + kv("h", G.podHits[i]) + kv("m", G.podHits[i] ? G.podSum[i] / G.podHits[i] : 0) + (maj.etat ? kv("mj", maj.res[i]) + kv("mp", maj.nb ? 100L * maj.recus[i] / maj.nb : 0) : String()) + "}";
  }
  s += "]";
  if (arg("map", 0, 1)) {   // signal entre chaque paire de pods
    s += ",\"ref\":" + String(cfg.ref) + ",\"map\":[";
    for (uint8_t i = 0; i < nPods; i++) {
      s += i ? ",[" : "[";
      for (uint8_t j = 0; j < nPods; j++) s += String(j ? "," : "") + (i == j || !online(i) || !online(j) ? 0 : between(i, j));
      s += "]";
    }
    s += "]";
  }
  s += "}"; json(std::move(s));
}
uint32_t empreinte() {   // change dès que la page a du nouveau à montrer
  const uint32_t now = millis();
  const int32_t avant = G.run ? (int32_t)(G.start - now) : 0;
  uint32_t h = 2166136261u;
  auto plus = [&h](uint32_t v) { h = (h ^ v) * 16777619u; };
  plus(G.run | G.played << 1); plus(avant > 0 ? (avant - 1) / 1000 + 1 : 0); plus(G.start); plus(G.hits[0] | (uint32_t)G.hits[1] << 16); plus(G.own[0] | (uint32_t)G.own[1] << 16); plus(G.miss | (uint32_t)G.bad << 16);
  plus(G.lives | G.level << 8 | G.phase << 16 | (uint32_t)G.side << 24); plus(G.waves); plus(menu.etat | menu.jeu << 8); plus(check.until ? check.todo | (uint32_t)check.ok << 16 : 0); plus(listeV); plus(maj.etat); plus(cale.etat | cale.coups << 8 | (cale.fen != 0) << 16 | surTable << 17 | testFait() << 18);
  if (majOn() || ping.until) plus(now / 250);
  for (uint8_t i = 0; i < nPods; i++) {
    plus(online(i) | pods[i].charge << 1 | pods[i].faults << 8);
    if (cale.etat) { const auto& p = cale.p[i]; plus(p.n | p.seuil << 8 | p.table << 16 | (uint32_t)p.tape << 24); plus(p.rate); }
    plus(G.s[i].role ? G.s[i].round : (int32_t)(shown[i].until - now) > 0 ? 0x10000u | shown[i].col : 0);
  }
  return h;
}
void sendStats() {   // prend la clé juste le temps de copier : mettre en forme 240 parties est long
  static Run runs[RUNS];
  static Totals tot;
  static uint32_t coupsJ[JOUEURS];
  uint8_t nPods;
  { Verrou v; heure(strtoul(param("t").c_str(), nullptr, 10)); memcpy(runs, ::runs, sizeof runs); memcpy(coupsJ, ::coupsJ, sizeof coupsJ); tot = ::tot; nPods = ::nPods; }
  uint16_t n = min<uint32_t>(tot.n, RUNS);
  String s;
  s.reserve(700 + n * 60);
  s = "{\"n\":" + String(tot.n) + ",\"hits\":" + tot.hits + ",\"secs\":" + tot.secs + ",\"games\":[";
  for (uint8_t i = 0; i < MODES; i++) s += String(i ? "," : "") + tot.games[i];
  s += "],\"pod\":[";
  for (uint8_t i = 0; i < nPods; i++) s += String(i ? "," : "") + tot.pod[i];
  s += "],\"jt\":[";
  for (uint8_t i = 0; i < JOUEURS; i++) s += String(i ? "," : "") + coupsJ[i];
  s += "],\"r\":[";
  char b[90];
  for (uint16_t i = 0; i < n; i++) {   // de la plus ancienne à la plus récente
    const Run& r = runs[(tot.n - n + i) % RUNS];
    snprintf(b, sizeof b, "%s[%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]", i ? "," : "", (unsigned long)r.at, r.mode, r.info & 31, r.info >> 5 & 3, r.info >> 7, r.score, r.avg, r.best, r.hits, r.miss, r.bad, r.dur & 4095, r.el & 4095, r.dur >> 12, r.el >> 12);
    s += b;
  }
  s += "]}"; json(std::move(s));
}
bool pris(bool jeu = true) {   // pas maintenant : une partie, ou une mise à jour
  if (majOn() || rebootAt) answer(409, "Une mise à jour est en cours : attends la fin."); else if (jeu && G.run) answer(409, "Arrête d'abord la partie."); else return false;
  return true;
}
void sendJoueurs() {
  uint8_t n = JOUEURS;
  while (n && !joueurs[n - 1].nom[0]) n--;
  String s = "{\"v\":" + String(listeV) + ",\"j\":[";
  for (uint8_t i = 0; i < n; i++) s += String(i ? ",[\"" : "[\"") + joueurs[i].nom + "\"," + joueurs[i].c + "]";
  s += "]}"; json(std::move(s));
}
void setJoueur() {   // ajoute (id=0), change, ou efface (nom vide) un joueur ; répond par son numéro
  uint8_t id = arg("id", 0, JOUEURS);
  String n = param("nom");
  for (size_t i = 0; i < n.length(); i++) if ((uint8_t)n[i] < 32 || n[i] == 127 || n[i] == '"' || n[i] == '\\') n = "";
  if ((!id && !n.length()) || n.length() > 24) { answer(400, "Un nom court, sans guillemet."); return; }
  if (!id) {
    while (id < JOUEURS && joueurs[id].nom[0]) id++;
    if (id == JOUEURS) { answer(409, "Déjà 15 joueurs : enlèves-en un d'abord."); return; }
    id++;
  }
  if (!n.length() && pris()) return;   // effacer relit tout le journal : pas en pleine partie
  if (n.length()) { Joueur j = {}; memcpy(j.nom, n.c_str(), n.length()); j.c = arg("c", 0, 31); joueurs[id - 1] = j; }
  else oublieJoueur(id);
  prefs.putBytes("joueurs", joueurs, sizeof joueurs); listeV++;
  answer(200, String(id).c_str());
}
void begin(uint8_t mode, const bool* use) {   // remet tout à zéro et lance le compte à rebours ; les réglages du jeu suivent
  if (G.run) stopGame(true);
  endCheck();
  uint16_t round = G.round;
  uint8_t n = 0, k = 0;
  G = {};
  G.round = round; memcpy(G.use, use, sizeof G.use);
  G.mode = mode; G.lives = 3; G.niv = 1; G.per = 700;
  G.branches = cfg.branche ? 0xFFFF : 0;
  for (uint8_t i = 0; i < nPods; i++) { n += use[i]; if (use[i] && pods[i].charge) G.branches |= 1 << i; }   // choisi alors qu'il chargeait : il joue branché
  for (uint8_t i = 0; i < nPods; i++) if (use[i]) G.camp[i] = k++ >= (n + 1) / 2;   // première moitié : bleus ; seconde : orange
  if (turns(mode)) G.side = random(2);
  G.start = millis() + 3000; G.next = G.start;
  for (Lane& l : G.lane) { l.last = -1; l.at = G.start; }
  G.run = G.played = true;
}
void lisForce() { const long f = param("th").toInt(); seuil = f > 0 ? constrain(f, 16, SEUIL_MAX) : testFait() ? 0 : SEUIL_USINE; }   // 0 : celle du test de la table
void startGame() {
  if (pris(false)) return;
  uint8_t mode = arg("mode", 0, MODES - 1), n = 0;
  long mask = arg("pods", 0, 0xFFFF), quand = cfg.branche ? 0xFFFF : arg("br", 0, 0xFFFF);   // br : les pods qu'on veut faire jouer même en charge
  bool use[MAX_PODS] = {}, cote = false;
  for (uint8_t i = 0; i < nPods; i++) if (online(i) && mask >> i & 1) {
    if (pods[i].charge && !(quand >> i & 1)) cote = true; else { use[i] = true; n++; }
  }
  if (n < MIN_PODS[mode]) { answer(409, (String("Ce jeu demande au moins ") + MIN_PODS[mode] + (MIN_PODS[mode] > 1 ? " pods allumés." : " pod allumé.") + (cote ? " Ceux en charge restent de côté." : "")).c_str()); return; }
  lisForce();
  begin(mode, use);
  G.dur = arg("dur", 5, 600); G.gap = arg("gap", 200, 5000); G.rnd = arg("rnd", 0, 1); G.far = arg("far", 0, 1);
  G.lim = G.timeout = arg("to", 500, 20000);
  G.fx = mode == MECHE ? arg("fx", SABLIER, DECOMPTE) : arg("fx", FIXE, SABLIER); G.cut = arg("cut", 0, 1); G.per = arg("per", 350, 3000); G.col = arg("col", ROUGE, JAUNE);
  if (mode == MECHE && G.fx != SABLIER && G.fx != BOMBE) G.fx = DECOMPTE;
  G.at = heure(strtoul(param("t").c_str(), nullptr, 10)); G.niv = arg("niv", 0, 3); G.pts = arg("pts", 1, 30);
  for (uint8_t k = 0; k < 2; k++) { uint8_t j = arg(k ? "j2" : "j1", 0, JOUEURS); G.j[k] = j && joueurs[j - 1].nom[0] ? j : 0; }
  if (mode == PARCOURS) {   // tr : l'ordre des pods tracé sur la page, « 0.3.1 »
    const String s = param("tr");
    for (const char* p = s.c_str(); *p && G.len < sizeof G.seq;) {
      char* q;
      long i = strtol(p, &q, 10);
      if (q == p) break;
      if (i >= 0 && i < nPods && use[i]) G.seq[G.len++] = i;
      p = *q ? q + 1 : q;
    }
    if (G.len < 2) G.len = 0;
  }
  answer(200, "ok");
}
void allOff() {   // tout éteindre, pour le sac ou le colis : il faudra deux tapes rapides pour réveiller un pod
  if (G.run) { countOwners(); stopGame(true); }
  endCheck();
  bye = SLEEP; byeAt = (millis() + 1500) | 1;
}
void menuLoop() {
  uint32_t now = millis();
  if (scoreAt && (int32_t)(now - scoreAt) >= 0) { scoreAt = 0; showScore(); }
  if (menu.etat == SCORE && depuis(menu.at, now) > (int32_t)(POINTS_MS + 1000)) endCheck();   // le message de fin s'est perdu
  if (menu.etat != OUVERT || depuis(menu.at, now) < (int32_t)CHOIX_MS) return;
  const uint8_t jeu = menu.jeu;   // plus de tape : c'est parti
  if (jeu == NSANS) { allOff(); return; }
  bool use[MAX_PODS] = {};
  for (uint8_t i = 0; i < nPods; i++) use[i] = plays(i);
  if (!enough(jeu)) { endCheck(); return; }   // des pods se sont éteints entre-temps
  const Sans& j = SANS[jeu];
  begin(j.mode, use);
  G.sans = true; G.dur = j.dur; G.gap = 400; G.lim = G.timeout = j.to; G.fx = j.fx; G.col = j.col; G.at = heure();
}
uint8_t updating = 0;   // 1 : le fichier arrive, 2 : il est bon, 3 : il ne rentre pas
struct { uint8_t k, v; uint32_t n; } cherche = {};   // la marque dans le fichier : lettres déjà trouvées, puis version ; n : taille reçue
void lisMarque(const uint8_t* d, size_t n) {   // le « C » du début n'y est qu'une fois : pas besoin de revenir en arrière
  for (size_t i = 0; i < n && !cherche.v; i++) {
    if (cherche.k == sizeof MARQUE.t) cherche.v = d[i];
    else if (d[i] == (uint8_t)MARQUE.t[cherche.k]) cherche.k++;
    else cherche.k = d[i] == (uint8_t)MARQUE.t[0];
  }
}
bool debutProg(bool notre) {   // un nouveau programme arrive : on le garde de côté, il part aux pods, puis le maître en change
  Verrou v;
  updating = 0;
  if (G.run || majOn() || !notre) return false;
  endCheck();
  if (Update.isRunning()) Update.abort();
  cherche = {};
  updating = 1;
  if (!Update.begin(UPDATE_SIZE_UNKNOWN)) return true;
  maj.etat = ARRIVE;
  showUntil = 0; color(0, 120, 255);
  return true;
}
void suiteProg(const uint8_t* d, size_t n) { lisMarque(d, n); cherche.n += n; if (Update.write((uint8_t*)d, n) != n) updating = 3; }
void finProg() {
  bool ok = Update.end(true) && updating == 1 && cherche.v >= RADIO;
  ok = esp_ota_set_boot_partition(esp_ota_get_running_partition()) == ESP_OK && ok;   // il est bon, mais on garde le nôtre tant que les pods n'ont pas le leur
  Verrou v;
  if (ok) updating = 2; else color(0, 0, 0);
  lastUse = millis();
}
void coupeProg() { Verrou v; Update.abort(); updating = 0; maj.etat = CALME; color(0, 0, 0); }   // envoi coupé en route

struct Route { const char* nom; void (*f)(); bool seul; };   // seul : il prend la clé lui-même
const Route ROUTES[] = {
  {"/", [] { rep.type = "text/html; charset=utf-8"; rep.plus = "Content-Encoding: gzip\r\nETag: \"" PAGE_ID "\"\r\nCache-Control: no-cache\r\n"; rep.fixe = PAGE; rep.taille = sizeof PAGE; }, true},
  {"/icone.png", [] { rep.type = "image/png"; rep.plus = "ETag: \"" PAGE_ID "\"\r\nCache-Control: no-cache\r\n"; rep.fixe = ICONE; rep.taille = sizeof ICONE; }, true},   // posé sur l'écran d'accueil du téléphone, le jeu s'ouvre comme une application
  {"/app.json", [] { json("{\"name\":\"Coup d'Pod\",\"short_name\":\"Coup d'Pod\",\"start_url\":\"/\",\"display\":\"standalone\",\"background_color\":\"#0a3541\",\"theme_color\":\"#7fdcec\",\"icons\":[{\"src\":\"/icone.png\",\"sizes\":\"192x192\",\"type\":\"image/png\"}]}"); }, true},
  {"/state", sendState},
  {"/carte", sendCarte},
  {"/start", startGame},
  {"/stop", [] { if (G.run) { countOwners(); stopGame(true); } answer(200, "ok"); }},
  {"/stats", sendStats, true},
  {"/raz", [] { clearRuns(); answer(200, "ok"); }},
  {"/joueurs", sendJoueurs},
  {"/joueur", setJoueur},
  {"/find", [] {
    long i = param("id").toInt();
    if (i >= 0 && i < nPods && !G.run) { endCheck(); show(i, BLANC, 6000, CLIGNOTE, 400, true); }
    answer(200, "ok");
  }},
  {"/liaison", [] {   // la page le redemande tant qu'elle est ouverte sur ce pod
    uint8_t i = arg("id", 0, MAX_PODS - 1);
    if (!i || !online(i) || pods[i].version <= ACCORD) { answer(409, "Ce pod ne répond pas à l'essai."); return; }
    if (!ping.until || ping.id != i) ping = {i};
    ping.until = (millis() + 5000) | 1;
    answer(200, "ok");
  }},
  {"/noire", sendNoire, true},
  {"/examen", [] {   // visite médicale : chaque pod se contrôle tout seul
    if (pris()) return;
    endCheck();
    const long mask = arg("pods", 0, 0xFFFF);
    for (uint8_t i = 0; i < nPods; i++) if (online(i) && (!mask || mask >> i & 1)) { exams[i] = {{}, stamp()}; Msg m = make(EXAM); m.round = numero(); command(i, m); }
    answer(200, "ok");
  }},
  {"/table", [] {   // le test de la table. 1 : commencer, 2 : passer à la suite, 0 : arrêter ; 3 : jouer avec ce qu'il a mesuré, 4 : revenir au réglage d'usine
    const long n = arg("n", 0, 4);
    if (!n) endCheck();
    else if (pris()) return;
    else if (n == 1) { if (!debutCale()) { answer(409, "Il faut un pod allumé, avec son capteur, et débranché du chargeur."); return; } }
    else if (n == 2) { if (cale.etat == T_TABLE) auxTapes(); else if (cale.etat == T_TAPES) finCale(); }
    else if (n == 3 && !testFait()) { answer(409, "Fais d'abord le test de la table."); return; }
    else { if (n == 4 && !caleOn()) cale.etat = T_NON; surTable = n == 3; seuil = surTable ? 0 : SEUIL_USINE; prefs.putBool("table", surTable); }
    answer(200, "ok");
  }},
  {"/sante", [] { if (!G.run) { endCheck(); showHealth(); } answer(200, "ok"); }},
  {"/couleurs", [] { if (!G.run) { endCheck(); showColors(); } answer(200, "ok"); }},
  {"/controle", [] {
    if (pris()) return;
    if (arg("fin", 0, 1)) endCheck(); else { lisForce(); startCheck(); }
    answer(200, "ok");
  }},
  {"/test", [] {   // essayer une lumière sur tous les pods
    if (!G.run) { endCheck(); for (uint8_t i = 0; i < nPods; i++) if (online(i)) show(i, arg("col", BLANC, JAUNE), 3000, arg("fx", FIXE, SABLIER), arg("per", 350, 3000)); }
    answer(200, "ok");
  }},
  {"/disco", [] {
    if (!G.run) { endCheck(); for (uint8_t i = 0; i < nPods; i++) if (online(i)) { show(i, NOIR, 6000, ARC); shown[i].col = COLS; } }
    answer(200, "ok");
  }},
  {"/camps", [] {   // montre qui a quel pod, le temps de les placer
    long mask = arg("pods", 0, 0xFFFF);
    uint8_t n = 0, k = 0;
    for (uint8_t i = 0; i < nPods; i++) n += online(i) && (mask >> i & 1);
    if (!G.run) { endCheck(); for (uint8_t i = 0; i < nPods; i++) if (online(i) && mask >> i & 1) show(i, team(k++ >= (n + 1) / 2), 15000); }
    answer(200, "ok");
  }},
  {"/set", [] {
    long p = param("pow").toInt();
    applyCfg(arg("lum", 10, 255), arg("vib", 0, 180), p == WIFI_POWER_13dBm || p == WIFI_POWER_17dBm ? p : WIFI_POWER_8_5dBm, arg("veille", 1, 60));
    cfg.branche = arg("ch", 0, 1); cfg.dalto = arg("da", 0, 1);
    prefs.putBytes("cfg", &cfg, sizeof cfg);
    answer(200, "ok");
  }},
  {"/metre", [] {   // pods posés à 1 m du maître : on retient ce signal
    int32_t sum = 0, n = 0;
    for (uint8_t i = 1; i < nPods; i++) if (online(i) && near[i]) { sum += between(0, i); n++; }
    if (!n) { answer(409, "Allume au moins un autre pod."); return; }
    cfg.ref = sum / n - (cfg.power - WIFI_POWER_8_5dBm) / 4;   // ramené à la portée normale
    prefs.putBytes("cfg", &cfg, sizeof cfg);
    answer(200, "ok");
  }},
  {"/wifi", [] {
    String n = param("ssid"), k = param("pass");
    if (!n.length() || n.length() > 32 || k.length() < 8 || k.length() > 63 || !plain(n) || !plain(k)) { answer(400, "Nom de 1 à 32 caractères, mot de passe de 8 à 63, sans accent ni guillemet."); return; }
    if (pris(false)) return;
    prefs.putString("ssid", n); prefs.putString("pass", k);
    answer(200, "ok");
    rebootAt = (millis() + 800) | 1;
  }},
  {"/qr", [] { json(String(String("{\"n\":\"") + ssid + "\",\"k\":\"" + pass + "\"}")); }},   // pour le code à scanner
  {"/dodo", [] { if (pris(false)) return; allOff(); answer(200, "ok"); }},
  {"/simple", [] {   // ce pod rend sa couronne et libère les autres
    if (pris()) return;
    endCheck();
    prefs.putBool("master", false);
    answer(200, "ok");
    bye = FREE; byeAt = (millis() + 1500) | 1;
  }},
  {"/maj", [] {   // la réponse, quand tout le fichier est arrivé
    bool ok = updating == 2;
    if (ok) startMaj(true, cherche.n, cherche.v); else if (updating) maj.etat = CALME;
    answer(ok ? 200 : 409, ok ? "ok" : updating ? "Ce fichier ne va pas. Prends mise_a_jour.bin." : majOn() ? "Une mise à jour est déjà en cours." : "Arrête d'abord la partie, puis recommence depuis cette page.");
    updating = 0;
  }},
  {"/envoie", [] {   // notre programme, pour les pods en retard
    if (pris()) return;
    uint32_t taille = 0;
    if (!imageOk(esp_ota_get_running_partition(), &taille)) { answer(409, "Le maître n'arrive pas à relire son programme."); return; }
    endCheck();
    startMaj(false, min<uint32_t>(taille + 64, esp_ota_get_running_partition()->size), VERSION);
    answer(200, "ok");
  }},
  {"/majstop", [] {
    if (maj.etat > ARRIVE && maj.etat < BASCULE) { for (uint8_t i = 0; i < 4; i++) { sayNeuf(0); delay(20); } endMaj(CALME); }
    answer(200, "ok");
  }},
  {"/forget", [] {   // oublie les pods absents
    if (pris()) return;
    endCheck();
    uint8_t n = 1;
    memset(near, 0, sizeof near); memset(ordre, 0, sizeof ordre);
    for (uint8_t i = 1; i < nPods; i++) if (online(i)) { tot.pod[n] = tot.pod[i]; exams[n] = exams[i]; crashs[n] = crashs[i]; vu.pb[n] = vu.pb[i]; vu.charge[n] = vu.charge[i]; pods[n++] = pods[i]; } else esp_now_del_peer(pods[i].mac);
    for (uint8_t i = n; i < MAX_PODS; i++) { tot.pod[i] = 0; exams[i] = {}; crashs[i] = {}; vu.pb[i] = vu.charge[i] = 0; }
    vu.la = (1UL << n) - 1;   // ceux qui restent sont tous là
    prefs.putBytes("tot", &tot, sizeof tot);
    const uint16_t round = G.round;
    nPods = n; G = {}; G.round = round; savePods();
    answer(200, "ok");
  }},
};
bool traite(const char* nom) {   // prépare la réponse dans rep ; faux si cette page n'existe pas
  rep.code = 200; rep.type = TEXTE; rep.plus = "Cache-Control: no-store\r\n"; vide(rep.texte); rep.fixe = nullptr; rep.taille = 0;
  for (const Route& r : ROUTES) if (!strcmp(r.nom, nom)) {
    if (r.seul) r.f(); else { Verrou v; r.f(); }
    return true;
  }
  return false;
}

// ---- Partie "maître" : le serveur web ----
// Il vit dans sa propre tâche et n'attend jamais personne : un téléphone lent, coupé au mauvais moment ou parti ne retient ni le jeu, ni les autres téléphones.
// La page s'abonne à /direct : le maître lui envoie l'état du jeu dès qu'il change, sans qu'elle ait à le redemander.
#ifndef SIMU
#ifndef PORT_WEB
#define PORT_WEB 80
#endif
constexpr uint32_t PLACE = 65000;               // mémoire gardée libre pour la radio et le Wi-Fi : en dessous, les demandes attendent que les réponses déjà prêtes soient parties
constexpr uint8_t TELS = 13, DIRECTS = 8;   // la puce a 16 prises réseau : une pour écouter, deux gardées libres ; 8 téléphones suivis en direct, les suivants redemandent
struct Tel {
  int fd = -1;
  bool direct = false, carte = false, sale = false, garde = false, fini = false, servi = false;   // carte : avec les distances ; sale : il a manqué un envoi ; garde : la connexion resservira ; fini : tout est dit, on attend qu'il raccroche ; servi : il a déjà eu une réponse
  uint32_t vu = 0, corps = 0;                 // dernier signe de vie ; octets de programme encore attendus
  uint8_t saut = 4;                           // envoi en formulaire (page d'avant la version 10) : le fichier commence après une ligne vide, dont voici les signes déjà vus
  String lu, dit;                             // ce qui arrive ; ce qui reste à lui envoyer : l'en-tête…
  std::shared_ptr<String> texte;              // … puis la réponse, une seule en mémoire pour tous ceux qui suivent en direct…
  size_t fait = 0, reste = 0;
  const uint8_t* fixe = nullptr;              // … ou un fichier, lu directement dans le programme
  size_t aDire() const { return dit.length() + (texte ? texte->length() : 0); }
  bool occupe() const { return fait < aDire() || reste; }
};
Tel tels[TELS];
Tel* envoyeur = nullptr;                      // celui qui envoie un nouveau programme
void raccroche(Tel& t) {
  if (envoyeur == &t) { envoyeur = nullptr; coupeProg(); }
  close(t.fd);
  vide(t.lu); vide(t.dit);
  t = Tel();
}
void ecrit(Tel& t) {   // donne au téléphone ce qu'il peut prendre tout de suite ; le reste attendra qu'il ait de la place
  while (t.occupe()) {
    const size_t tete = t.dit.length(), tout = t.aDire();
    const bool fichier = t.fait >= tout;
    const void* d = t.fait < tete ? t.dit.c_str() + t.fait : fichier ? (const char*)t.fixe : t.texte->c_str() + (t.fait - tete);
    const int n = send(t.fd, d, min<size_t>(t.fait < tete ? tete - t.fait : fichier ? t.reste : tout - t.fait, 2872), MSG_DONTWAIT);
    if (n <= 0) { if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOMEM || errno == ENOBUFS)) return; raccroche(t); return; }
    t.vu = millis();
    if (fichier) { t.fixe += n; t.reste -= n; } else t.fait += n;
  }
  vide(t.dit); t.texte.reset(); t.fait = 0;
  if (!t.garde && !t.direct) { shutdown(t.fd, SHUT_WR); t.fini = true; }
}
String entete(const String& tete, const char* nom) {   // la valeur d'une ligne d'en-tête, majuscules ou non
  const size_t k = strlen(nom);
  for (int i = tete.indexOf('\n'); i >= 0; i = tete.indexOf('\n', i + 1)) {
    const char* p = tete.c_str() + i + 1;
    if (strncasecmp(p, nom, k) || p[k] != ':') continue;
    for (p += k + 1; *p == ' ';) p++;
    const char* q = p;
    while (*q && *q != '\r') q++;
    return tete.substring(p - tete.c_str(), q - tete.c_str());
  }
  return String();
}
void reponds(Tel& t, bool corps = true) {   // envoie ce que contient rep
  t.dit = String("HTTP/1.1 ") + rep.code + (rep.code == 200 ? " OK" : rep.code == 302 ? " Found" : rep.code == 304 ? " Not Modified" : " Non") + "\r\n";
  if (rep.code != 304) t.dit += String("Content-Type: ") + rep.type + "\r\nContent-Length: " + (unsigned)(rep.fixe ? rep.taille : rep.texte.length()) + "\r\n";
  t.dit += rep.plus; t.dit += t.garde ? "\r\n" : "Connection: close\r\n\r\n";
  t.fait = 0; t.servi = true;
  if (corps && rep.fixe) { t.fixe = rep.fixe; t.reste = rep.taille; }
  else if (corps && rep.texte.length() < 1200) t.dit += rep.texte;   // tout dans le même envoi
  else if (corps) t.texte = std::make_shared<String>(std::move(rep.texte));
  vide(rep.texte);
  ecrit(t);
}
void programme(Tel& t, const uint8_t* d, size_t n) {   // un morceau du nouveau programme ; refusé, on le laisse arriver sans rien en faire : le téléphone n'écoute la réponse qu'après
  n = min<size_t>(n, t.corps);
  t.corps -= n; t.vu = millis();
  for (; n && t.saut < 4; d++, n--) t.saut = *d == "\r\n\r\n"[t.saut] ? t.saut + 1 : *d == '\r';
  if (envoyeur == &t && n) suiteProg(d, n);
  if (t.corps) return;
  if (envoyeur && envoyeur != &t) { traite(""); answer(409, "Une mise à jour est déjà en cours."); reponds(t); return; }
  if (envoyeur) finProg();
  envoyeur = nullptr;
  traite("/maj");
  reponds(t);
}
bool demande(Tel& t) {   // une demande complète est arrivée ? On y répond
  const int fin = t.lu.indexOf("\r\n\r\n");
  if (fin < 0) return false;
  const String tete = t.lu.substring(0, fin + 2);
  const int a = tete.indexOf(' '), b = tete.indexOf(' ', a + 1), ligne = tete.indexOf('\r');
  if (a < 3 || b < 0 || b > ligne) { raccroche(t); return false; }
  const String quoi = tete.substring(0, a);
  String cible = tete.substring(a + 1, b), lien = entete(tete, "connection");
  const uint32_t corps = strtoul(entete(tete, "content-length").c_str(), nullptr, 10);
  if (cible.startsWith("http://")) { const int s = cible.indexOf('/', 7); cible = s < 0 ? String("/") : cible.substring(s); }
  const int q = cible.indexOf('?');
  dem.args = q < 0 ? String() : cible.substring(q + 1);
  if (q >= 0) cible.remove(q);
  lien.toLowerCase();
  t.garde = tete.substring(b, ligne) == " HTTP/1.1" && lien.indexOf("close") < 0;
  if (quoi == "POST" && cible == "/maj") {
    t.corps = corps;
    if (entete(tete, "content-type").startsWith("multipart")) t.saut = 0;
    if (!envoyeur && debutProg(entete(tete, "x-pod").length())) envoyeur = &t;   // seule notre page sait ajouter X-Pod : un autre site ouvert sur le téléphone ne peut pas envoyer de programme
    if (entete(tete, "expect").length()) send(t.fd, "HTTP/1.1 100 Continue\r\n\r\n", 25, MSG_DONTWAIT);
    const String debut(std::move(t.lu));
    programme(t, (const uint8_t*)debut.c_str() + fin + 4, debut.length() - fin - 4);
    return false;
  }
  if (corps > 2000) { raccroche(t); return false; }
  if (t.lu.length() < fin + 4 + corps) return false;   // la suite arrive
  if (corps) dem.args = t.lu.substring(fin + 4, fin + 4 + corps);
  t.lu.remove(0, fin + 4 + corps);
  if (cible == "/direct") {
    uint8_t n = 0;
    for (const Tel& x : tels) n += x.fd >= 0 && x.direct;
    if (n < DIRECTS) {
      t.direct = t.sale = true; t.carte = arg("map", 0, 1);
      t.dit = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n\r\nretry: 1000\n\n"; t.fait = 0;
      ecrit(t);
      return false;
    }
    traite(""); answer(503, "Trop de téléphones en direct.");
  } else if (quoi != "GET" && quoi != "POST" && quoi != "HEAD") { traite(""); answer(405, "Non."); }
  else if (!traite(cible.c_str())) { rep.code = 302; rep.plus = "Location: http://192.168.4.1/\r\nCache-Control: no-store\r\n"; }   // toute autre adresse mène au jeu
  if (rep.fixe && entete(tete, "if-none-match").indexOf(PAGE_ID) >= 0) { rep.code = 304; rep.fixe = nullptr; rep.plus = "ETag: \"" PAGE_ID "\"\r\nCache-Control: no-cache\r\n"; }   // le téléphone a déjà cette page
  reponds(t, quoi != "HEAD");
  return true;
}
bool auLarge() {   // assez de mémoire pour une réponse de plus ? Si aucune n'est en route, attendre n'en rendrait pas
  if (ESP.getFreeHeap() > PLACE) return true;
  for (const Tel& x : tels) if (x.fd >= 0 && x.occupe()) return false;
  return true;
}
void suite(Tel& t) { while (t.fd >= 0 && t.lu.length() && !t.corps && !t.direct && !t.fini && !t.occupe() && auLarge() && demande(t)) {} }
void ecoute(Tel& t) {
  static uint8_t d[1460];
  const int n = recv(t.fd, d, sizeof d, MSG_DONTWAIT);
  if (n <= 0) { if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return; raccroche(t); return; }
  if (t.fini || t.direct) return;             // il n'a plus rien à demander
  t.vu = millis();
  if (t.corps) { programme(t, d, n); return; }
  if (t.lu.length() + n > 4000) { raccroche(t); return; }
  t.lu.concat((const char*)d, n);
}
Tel* place(uint32_t now) {   // pour un nouveau venu : une place libre, sinon celle d'une connexion au repos. Rien = il patiente
  if (!auLarge()) return nullptr;
  Tel* t = nullptr;
  int32_t mieux = 0;
  bool muettes = false;
  for (Tel& x : tels) {
    if (x.fd < 0) return &x;
    if (x.direct || x.corps || x.occupe()) continue;
    const bool muette = !x.servi || x.fini;   // elle n'a encore rien demandé, ou tout est dit : elle part la première
    const int32_t repos = depuis(x.vu, now) - (muette ? 0 : 1000);
    muettes |= muette;
    if (!t || repos > mieux) { t = &x; mieux = repos; }
  }
  return t && mieux > (muettes ? 250 : -750) ? t : nullptr;   // personne n'est coupé avant un quart de seconde : sa demande est peut-être en route
}
void accueille(Tel* t, int fd) {
  if (t->fd >= 0) raccroche(*t);
  int un = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &un, sizeof un);
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  t->fd = fd; t->vu = millis();
}
void diffuse() {   // l'état du jeu, à tous ceux qui suivent en direct : dès qu'il change, et au moins une fois par seconde
  static uint32_t der = 0, avant = 0;
  const uint32_t now = millis();
  if (now - der < 40) return;
  bool qui[2] = {false, false}, vite = false;
  for (const Tel& t : tels) if (t.fd >= 0 && t.direct) { qui[t.carte] = true; vite |= t.sale && !t.occupe(); }
  if (!qui[0] && !qui[1]) return;
  uint32_t e;
  { Verrou v; e = empreinte(); }
  if (e == avant && now - der < 1000 && !vite) return;
  avant = e; der = now;
  for (uint8_t k = 0; k < 2; k++) if (qui[k]) {
    dem.args = k ? "map=1" : ""; dem.direct = true;
    traite("/state");
    dem.direct = false;
    auto s = std::make_shared<String>("data: ");
    s->reserve(rep.texte.length() + 10);
    *s += rep.texte; *s += "\n\n"; vide(rep.texte);
    for (Tel& t : tels) if (t.fd >= 0 && t.direct && t.carte == k) {
      t.sale = t.occupe();                     // il n'a pas fini de lire l'état d'avant : il aura le plus récent dès qu'il sera prêt
      if (!t.sale) { t.texte = s; t.fait = 0; ecrit(t); }
    }
  }
}
void tacheWeb(void*) {
  const int porte = socket(AF_INET, SOCK_STREAM, 0);
  int un = 1;
  setsockopt(porte, SOL_SOCKET, SO_REUSEADDR, &un, sizeof un);
  sockaddr_in ici = {};
  ici.sin_family = AF_INET; ici.sin_port = htons(PORT_WEB); ici.sin_addr.s_addr = htonl(INADDR_ANY);
  if (porte < 0 || bind(porte, (sockaddr*)&ici, sizeof ici) || listen(porte, 6)) { delay(1000); ESP.restart(); }   // 6 : la file d'attente de la puce ; au-delà, le téléphone réessaie de lui-même
  fcntl(porte, F_SETFL, fcntl(porte, F_GETFL, 0) | O_NONBLOCK);
  taillePg = ESP.getSketchSize();
  for (;;) {
    fd_set lire, ecrire;
    FD_ZERO(&lire); FD_ZERO(&ecrire); FD_SET(porte, &lire);
    int haut = porte;
    for (const Tel& t : tels) if (t.fd >= 0) { FD_SET(t.fd, &lire); if (t.occupe()) FD_SET(t.fd, &ecrire); haut = max(haut, t.fd); }
    timeval tv = {0, 20000};
    const int n = select(haut + 1, &lire, &ecrire, nullptr, &tv);
    const uint32_t now = millis();
    webVu = stamp();
    for (Tel& t : tels) {
      if (n > 0 && t.fd >= 0 && FD_ISSET(t.fd, &ecrire)) ecrit(t);
      if (n > 0 && t.fd >= 0 && FD_ISSET(t.fd, &lire)) ecoute(t);
      suite(t);                               // sa demande suivante, ou celle qui attendait de la place
      const uint32_t dur = t.fini ? 1500 : t.corps ? 15000 : t.occupe() || t.lu.length() ? 8000 : 20000;   // il ne prend plus rien, ou ne finit pas sa phrase : on raccroche
      if (t.fd >= 0 && (t.occupe() || !t.direct) && (int32_t)(now - t.vu) > (int32_t)dur) raccroche(t);
    }
    if (n > 0 && FD_ISSET(porte, &lire)) for (uint8_t k = 0; k < 6; k++) {
      Tel* t = place(now);
      if (!t) { delay(5); break; }            // il patiente dans la file de la puce : quelques millièmes de seconde, plutôt qu'un refus
      const int fd = accept(porte, nullptr, nullptr);
      if (fd < 0) break;
      accueille(t, fd);
    }
    diffuse();
    delay(1);
  }
}
#else
void tacheWeb(void*) { taillePg = ESP.getSketchSize(); }
#endif

void initMaster() {
  nPods = 1;
  uint8_t macs[MAX_PODS * 6];
  size_t known = prefs.getBytes("macs", macs, (MAX_PODS - 1) * 6) / 6;
  for (size_t i = 0; i < known; i++) { memcpy(pods[nPods].mac, macs + i * 6, 6); addPeer(pods[nPods++].mac); }
  WiFi.softAPmacAddress(chief);
  loadRuns();
  loadForces();
  prefs.getBytes("noire", &ennuis, sizeof ennuis);
  ennuisAvant = ennuis.n;
  note(fiche.why == ESP_RST_SW || fiche.why == ESP_RST_DEEPSLEEP || fiche.why == ESP_RST_USB ? N_REVENU : N_DEMARRE, 0, fiche.why, VERSION);   // un démarrage voulu n'est pas un ennui
  if (crash.raison) recoisPlantage(0, crash, !crashNeuf);
  G.round = random(1, 65000);   // un pod resté allumé ne doit pas reconnaître un ancien numéro
  naissance = random(1, 1000000);
  dns.start(53, "*", WiFi.softAPIP());
  xTaskCreate(tacheWeb, "web", 9216, nullptr, 1, nullptr);
}

// ---- Veille : une frappe ou le chargeur réveille le pod (seules les broches 0 à 5 du C3 savent le faire) ----
void sleepNow(bool travel) {   // travel : il faut deux tapes rapides, pour ne pas se réveiller dans un sac
  sure();
  color(0, 0, 0); railOff();
  for (uint8_t pin : {PIN_LED, PIN_LED_EN, PIN_MOTOR}) {   // maintenues à 0 pendant la veille
    pinMode(pin, OUTPUT); digitalWrite(pin, LOW); gpio_hold_en((gpio_num_t)pin);
  }
  meute.voyage = travel;
  if (charge) {   // sur le chargeur, il se réveille un instant toutes les 20 s, et garde sa vitesse de charge en dormant
    if (meute.vite) gpio_hold_en((gpio_num_t)PIN_VITE);
    esp_sleep_enable_timer_wakeup(SIESTE_MS * 1000ULL);
    if (!sieste) for (uint8_t i = 0; i < 3; i++) { sayCharge(true); delay(15); }
  }
  gpio_deep_sleep_hold_en();
  wr(ADXL, 0x1D, 40);
  if (travel) { wr(ADXL, 0x22, 64); wr(ADXL, 0x23, 255); }   // la deuxième tape : entre 80 et 400 ms après la première
  wr(ADXL, 0x2E, travel ? 0x20 : 0x40);
  bool plug = !charge;   // déjà sur le chargeur : on n'attend pas ce signal, il est là
#if ESP_IDF_VERSION_MAJOR >= 6   // cœur Arduino esp32 4.x
  esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << PIN_INT, ESP_GPIO_WAKEUP_GPIO_HIGH);
  if (plug) esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << PIN_CHRG, ESP_GPIO_WAKEUP_GPIO_LOW);
#else
  esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_INT, ESP_GPIO_WAKEUP_GPIO_HIGH);
  if (plug) esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_CHRG, ESP_GPIO_WAKEUP_GPIO_LOW);
#endif
  clearTap();
  esp_deep_sleep_start();
}

// ---- Santé du pod, une fois par seconde ----
void checkSelf(uint32_t now) {
  static uint8_t cherche = 0;   // un capteur absent fait attendre un peu : en partie, on ne le cherche que toutes les 5 s
  if (hasAdxl || !busy || ++cherche >= 5) {
    cherche = 0;
    bool la = rd(ADXL, 0x00, 1) == 0xE5;
    if (!la && hasAdxl) { debloque(); la = rd(ADXL, 0x00, 1) == 0xE5; }
    if (la != hasAdxl || (la && !capteurRegle())) { initSensors(); reprises++; }   // fil débranché, rebranché, ou capteur remis à zéro par un choc
  }
  faults = hasAdxl ? faults & ~CAPTEUR : faults | CAPTEUR;
  fiche.temp = constrain((int)temperatureRead() + 40, 1, 255); fiche.ram = ESP.getFreeHeap() / 1024; fiche.up = min<uint32_t>(now / 60000, 65535);
  myMv = batteryMv();
  uint8_t c = readCharge();
  if (c && !charge && !lit && !busy) { animate(0, 255, 0, c == 1 ? CHARGE : JAUGE, c == 1 ? gauge(myMv) : NUM_LEDS, 0); showUntil = (now + 5000) | 1; }   // on vient de le brancher : il montre sa pile
  if (c != 1) appelAt = 0;
  else if (charge != 1) { meute.n = meute.pal = 0; appelAt = (now + APPEL_MS) | 1; }   // charge douce, le temps de compter les autres pods de la pile
  bool leaves = charge && !c;
  charge = c;
  measureCharge();
  if (c || leaves) sayCharge(false);
  for (uint8_t i = meute.n; i--;) if (depuis(vuAt[i], now) > (int32_t)(3 * SIESTE_MS)) forget(i);
  vite(c == 1 && (int32_t)(now - appelAt) >= 0 && myTurn());
  bool low = !charge && myMv && myMv < LOW_MV + (faults & PILE ? 120 : 0);   // 120 mV de marge : quand les 46 LED s'allument, la pile baisse d'une centaine de mV
  faults = low ? faults | PILE : faults & ~PILE;
  static uint8_t empty = 0, wait = 0;
  empty = !charge && myMv && myMv < EMPTY_MV ? empty + 1 : 0;               // dix secondes de suite : ce n'est pas un simple creux
  if (empty == 7) { lit = false; animate(255, 0, 0, CLIGNOTE, 400, 0); showUntil = (now + 3000) | 1; }
  if (empty >= 10) { Serial.println("Pile vide : je dors. Recharge-moi."); sleepNow(false); }
  if (++wait >= 12) {                                            // pile faible, hors partie : un éclat rouge sur un quart de la couronne
    wait = 0;
    if (low && !busy && !anim.on) { animate(255, 0, 0, JAUGE, 12, 0); showUntil = (now + 250) | 1; }
  }
}

// ---- Sieste : un instant réveillé, sans lumière ni bruit, pour dire où en est la charge ----
void napLoop() {
  static uint32_t end = 0, sayAt = 0, look = 0;
  static uint8_t say = 3;     // il le dit trois fois : un message peut se perdre
  static bool roll = false;   // l'appel : on écoute assez longtemps pour entendre toute la pile
  uint32_t now = millis();
  Packet p;
  while (xQueueReceive(rxq, &p, 0)) if (p.m.type == WATT) hearCharge(p.m, roll);
  if (tapped) { ESP.restart(); return; }
  if (!look || depuis(look, now) >= 1000) {
    look = now | 1;
    myMv = batteryMv();
    charge = readCharge();
    if (!charge) { if (meute.voyage) sleepNow(true); else ESP.restart(); return; }   // débranché : on va sûrement jouer, il se réveille pour de bon
    measureCharge();
  }
  if (!end) {
    roll = ++meute.siestes >= RAPPEL;
    if (roll) { meute.siestes = 0; for (uint8_t i = 0; i < meute.n; i++) meute.v[i].vu = false; }
    end = (now + (roll ? APPEL_MS : 280)) | 1;
    sayAt = now;
  }
  if (say && (int32_t)(now - sayAt) >= 0) { say--; sayAt = now + 60; sayCharge(true); }
  if (replyAt && (int32_t)(now - replyAt) >= 0) { replyAt = 0; sayCharge(false); }
  if ((int32_t)(now - end) >= 0) {
    if (roll) for (uint8_t i = meute.n; i--;) if (!meute.v[i].vu) forget(i);
    vite(charge == 1 && myTurn());
    sleepNow(meute.voyage);
    return;
  }
  delay(1);
}

// ---- Le dernier plantage : la puce a tout copié dans la flash avant de redémarrer. On en garde l'essentiel : outils/canal.py retrouve la ligne du programme. ----
bool estCode(uint32_t a) { return (a >= 0x42000000 && a < 0x42200000) || (a >= 0x40380000 && a < 0x403E0000); }
bool aPlante(uint8_t why) { return (why >= ESP_RST_PANIC && why <= ESP_RST_WDT) || why == ESP_RST_CPU_LOCKUP; }
void retiensPlantage(uint8_t why) {
  prefs.getBytes("crash", &crash, sizeof crash);
  if (esp_core_dump_image_check() != ESP_OK) return;
  auto* s = (esp_core_dump_summary_t*)malloc(sizeof(esp_core_dump_summary_t));
  if (s && esp_core_dump_get_summary(s) == ESP_OK) {
    char elf[9] = "", moi[9] = "";
    memcpy(elf, s->app_elf_sha256, 8);
    esp_app_get_elf_sha256(moi, sizeof moi);
    crash = {uint8_t(strcmp(elf, moi) ? 0 : VERSION), why, (uint8_t)s->ex_info.mcause, s->exc_task[0], (uint32_t)strtoul(elf, nullptr, 16), {s->exc_pc, s->ex_info.ra}};
    uint8_t n = 2;
    for (uint32_t i = 0; i + 4 <= s->exc_bt_info.dump_size && n < 5; i += 4) {
      uint32_t w;
      memcpy(&w, s->exc_bt_info.stackdump + i, 4);
      if (estCode(w) && w != crash.a[n - 1]) crash.a[n++] = w;
    }
    prefs.putBytes("crash", &crash, sizeof crash);
    crashNeuf = aPlante(why);   // sinon, une vieille trace laissée par un autre programme
  }
  free(s);
  esp_core_dump_image_erase();
}

// ---- Démarrage et boucle ----
void setup() {
#if ESP_IDF_VERSION_MAJOR >= 6   // cœur Arduino esp32 4.x
  sieste = esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER);
#else
  sieste = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
#endif
  vite(sieste && meute.vite);   // il garde sa vitesse de charge pendant qu'il donne des nouvelles
  for (uint8_t pin : {PIN_LED, PIN_LED_EN, PIN_MOTOR, PIN_VITE}) gpio_hold_dis((gpio_num_t)pin);
  pinMode(PIN_LED_EN, OUTPUT); digitalWrite(PIN_LED_EN, LOW);
  pinMode(PIN_CHRG, INPUT_PULLUP); pinMode(PIN_FULL, INPUT_PULLUP);
  Serial.begin(115200);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_MOTOR, OUTPUT);
  analogWrite(PIN_MOTOR, 0);
  leds.begin(); color(0, 0, 0);
  prefs.begin("pod");
  isMaster = prefs.getBool("master", false);
  if (isMaster) {
    prefs.getBytes("cfg", &cfg, sizeof cfg);
    ssid = prefs.getString("ssid", ssid); pass = prefs.getString("pass", pass);
    prefs.getBytes("chef", ancien, 6);
  }
  else prefs.getBytes("chef", chief, 6);
  ouvreBus();
  if (sieste && digitalRead(PIN_INT)) sieste = false;   // tapé juste à cet instant : on se réveille pour de bon
  initSensors();
  esp_reset_reason_t why = esp_reset_reason();
  fiche.why = why;
  if (why == ESP_RST_BROWNOUT) faults |= COUPURE;
  if (aPlante(why)) faults |= PLANTAGE;
  retiensPlantage(why);
  rxq = xQueueCreate(32, sizeof(Packet));
  cle = xSemaphoreCreateMutex();
  jeuTache = xTaskGetCurrentTaskHandle();
  vTaskPrioritySet(nullptr, 2);   // le jeu passe avant le serveur web

  if (isMaster && !sieste) { WiFi.mode(WIFI_AP); WiFi.softAP(ssid.c_str(), pass.c_str(), CHANNEL, 0, 8); }
  else {
    WiFi.mode(WIFI_STA);
    while (!WiFi.STA.started()) delay(10);
    esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE);
  }
  WiFi.setSleep(false);
  WiFi.setTxPower((wifi_power_t)cfg.power);   // certaines SuperMini décrochent à pleine puissance
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW en panne"); delay(1000); ESP.restart(); }
  esp_now_register_recv_cb(onRx);
  addPeer(BCAST);
  if (sieste) return;
  if (isMaster) initMaster();

  // Vert/bleu : ok (bleu = maître). Rouge : accéléromètre introuvable (il clignote sur le maître).
  if (!hasAdxl) animate(255, 0, 0, isMaster ? CLIGNOTE : FIXE, 400, 0); else if (isMaster) color(0, 0, 255); else color(0, 255, 0);
  showUntil = millis() + (hasAdxl ? 1000 : 2000);
  Serial.println("\n   Coup d'Pod !  Si tu lis ca, t'as du pod.\n");
  Serial.printf("%s | ADXL345 %s | batterie %u mV\n", isMaster ? "MAITRE" : "pod", hasAdxl ? "ok" : "ABSENT", batteryMv());
  enableLoopWDT();   // si le jeu se bloquait 5 secondes, la puce redémarrerait toute seule : la pile est à l'intérieur, on ne peut pas la débrancher
}
uint8_t ditCrash = 0; uint32_t ditCrashAt = 0;
void unTour() {
  static uint32_t lastHello = 0, bootDown = 0, bootUp = 0, tour = 0;
  uint32_t now = millis();
  static bool jeu = false;
  if (G.run && !jeu) retard = 0; else if (G.run && now - tour > retard) retard = now - tour;
  if (G.run && jeu && now - tour > 60) note(N_LENT, 0, min<uint32_t>(now - tour, 32767));
  jeu = G.run; tour = now;
  podLoop();
  Packet p;
  while (xQueueReceive(rxq, &p, 0)) {
    if (isMaster) { masterRx(p); continue; }
    if (p.m.type == WATT) { hearCharge(p.m, true); continue; }
    if (p.m.type == NEUF) { if (!noChief(chief) && !memcmp(p.mac, chief, 6)) hearNeuf(p.m); continue; }
    if (p.m.type == HELLO) { hear(p.m.id, p.m.id ? p.rssi : 0); continue; }   // un autre pod appelle : on note sa force
    if (p.m.type == WELCOME) {
      if (noChief(chief)) follow(p.mac); else if (memcmp(chief, p.mac, 6)) continue;   // ce n'est pas mon maître
      if (!linked) Serial.printf("Lie, pod %u\n", p.m.id + 1);
      relie(p.mac);
      chefV = p.m.thresh; myId = p.m.id; busy = p.m.fx;
      if (lit && p.m.round != litRound) { lit = false; color(0, 0, 0); }   // le maître ne nous attend plus : un message s'est perdu
      hear(0, p.rssi);
      applyCfg(p.m.bright, p.m.motor, p.m.power, p.m.sleepMin);
      ecouteChocs(p.m.vib);
      regleForce(p.m.per);
    } else if (!memcmp(chief, p.mac, 6)) { relie(p.mac); podCommand(p.m); }
  }
  if (now - lastHello >= 1000) {
    lastHello = now;
    checkSelf(now);
    forgetSilent();
    if (isMaster) { sendTo(BCAST, make(MAITRE)); pods[0].mv = myMv; pods[0].faults = faults; pods[0].version = VERSION; pods[0].charge = charge; pods[0].vite = meute.vite; pods[0].f = fiche; pods[0].reprises = reprises; busy = occupe(); regleForce(force(0)); }
    else { Msg h = make(HELLO); h.mv = myMv; h.vib = faults; h.thresh = VERSION; h.bright = charge; h.r = fiche.temp; h.g = fiche.why; h.ms = fiche.ram; h.per = fiche.up; memcpy(h.chief, chief, 6); h.round = lit || (rapport.reste && rapport.m.type == HIT) ? litRound : 0; h.b = reprises; h.id = linked ? myId : 0; memcpy(h.near, near, MAX_PODS); sendTo(BCAST, h); }
  }
  if (replyAt && (int32_t)(now - replyAt) >= 0) { replyAt = 0; sayCharge(false); }
  if (linked && millis() - lastWelcome > OFFLINE_MS) { esp_now_del_peer(masterMac); linked = false; }
  if (check.until && (int32_t)(now - check.until) >= 0) endCheck();
  if (now > 3000 && (!isMaster || webVu)) sure();
  if (webVu && (int32_t)(now - webVu.load()) > 30000 && !G.run && !majOn()) ESP.restart();   // le serveur ne répond plus : on repart à neuf
  if (!isMaster) neufLoop();
  if (isMaster) { majLoop(); gameLoop(); menuLoop(); caleLoop(now); insiste(now); pingLoop(now); noireLoop(now); }
  if (!isMaster && crashNeuf && linked && ditCrash < 3 && depuis(ditCrashAt, now) > 4000) { ditCrash++; ditCrashAt = now; raconte(N_PLANTE, 0, 0); }   // trois fois : un message peut se perdre

  if (digitalRead(PIN_BOOT)) { if (bootDown) bootUp = now; bootDown = 0; }
  else if (!bootDown) { bootDown = now | 1; if (!hasAdxl && now - bootUp > 30) { tapAt = now; tapped = true; } }   // sans capteur, BOOT remplace la tape ; 30 ms : un bouton rebondit
  else if (depuis(bootDown, now) > 3000) {
    prefs.putBool("master", !isMaster);
    prefs.remove("chef");                         // choix voulu : il ne rendra pas sa place
    prefs.remove("ssid"); prefs.remove("pass");   // mot de passe oublié : BOOT remet le Wi-Fi d'origine
    color(255, 255, 255);
    while (!digitalRead(PIN_BOOT)) { feedLoopWDT(); delay(10); }
    ESP.restart();
  }
  if (rebootAt && (int32_t)(millis() - rebootAt) >= 0) ESP.restart();
  if (byeAt) {   // on prévient les pods plusieurs fois, puis le maître s'endort ou redevient simple pod
    static uint32_t told = 0;
    if (now - told > 250) { told = now; for (uint8_t i = 1; i < nPods; i++) if (online(i)) command(i, make((Type)bye)); }
    if ((int32_t)(now - byeAt) >= 0) { byeAt = 0; if (bye == SLEEP) sleepNow(true); else ESP.restart(); }
  }
  if (G.run) lastUse = millis();
  // Sans maître, un pod attend 90 s ; posé sur le chargeur, 45 s, le temps de se faire connaître : endormi, il se charge plus vite.
  uint32_t idle = isMaster || linked ? cfg.sleepMin * 60000UL : charge ? 45000UL : min(cfg.sleepMin * 60000UL, 90000UL);
  if (hasAdxl && millis() - lastUse > idle) sleepNow(false);
}
void loop() {
  if (sieste) { napLoop(); return; }
  { Verrou v; unTour(); }
  delay(1);
}
