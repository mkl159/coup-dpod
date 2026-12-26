// Carte Arduino : « ESP32C3 Dev Module », USB CDC On Boot = Enabled (cœur esp32 4.0), bibliothèque Adafruit NeoPixel.
// COUP D'POD, le jeu de réflexes. Le MÊME programme va dans tous les pods.
// Un seul pod est le maître. Pour le choisir : 10 tapes de suite sur un pod sans maître, ou 3 s sur BOOT (après démarrage).
// Sans téléphone : 3 tapes rapides sur un pod éteint, puis une tape par jeu. Avec : la page du maître.
// Maître : Wi-Fi "Coup d'Pod" / mot de passe "tasdupod" au départ, page http://192.168.4.1
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <Adafruit_NeoPixel.h>
#include <Update.h>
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
constexpr uint8_t VERSION = 8;            // à augmenter à chaque programme : le maître signale les pods restés sur un ancien
constexpr uint16_t LOW_MV = 3400, EMPTY_MV = 3150;   // pile faible (15 %) ; pile vide : le pod s'endort pour la protéger

enum Type : uint8_t { HELLO, WELCOME, LIGHT, SHOW, OFF, HIT, MISS, SLEEP, FREE, WATT, CHOIX, MAITRE };   // MAITRE : « je mène un jeu », chaque seconde ; CHOIX : trois tapes sur ce pod, pour jouer sans téléphone ; WATT : « je suis sur le chargeur », pour les autres pods de la pile et pour la page
enum Fx : uint8_t { FIXE, CLIGNOTE, TOURNE, RESPIRE, SABLIER, BOMBE, ARC, JAUGE, CHARGE, DECOMPTE, TRAITS, POINTS, MATCH };   // JAUGE, CHARGE : per = nombre de LED allumées ; DECOMPTE : la couronne se vide, du vert au rouge
// Sans téléphone. TRAITS : per = numéro du jeu, un trait chacun ; POINTS : per LED allumées, une blanche toutes les dix ; MATCH : les bleus (octet bas de per) contre les orange (octet haut)
constexpr uint8_t SEULS = 6;               // les jeux 1 à 6 se jouent seul, les suivants à deux : traits bleus et orange
enum Pb : uint8_t { CAPTEUR = 1, PROGRAMME = 2, PILE = 4, SIGNAL = 8, COUPURE = 16, MUET = 32 };   // ce qui ne va pas sur un pod
struct __attribute__((packed)) Msg {
  uint32_t magic;
  uint8_t type, id;
  uint8_t r, g, b, fx, thresh, vib;         // LIGHT : pod à taper ; SHOW : simple signal lumineux
  uint8_t bright, motor, power, sleepMin;   // WELCOME : réglages communs, envoyés chaque seconde
  uint16_t round, ms, mv, per;              // ms : délai max (0 = sans limite) ou temps de réaction (HIT) ; per : période du clignotement
  uint8_t chief[6];                         // HELLO : le maître à qui ce pod obéit (des zéros : il en cherche un)
  int8_t near[MAX_PODS];                    // HELLO : signal reçu des autres pods, en dBm (0 = pas entendu). HELLO met aussi VERSION dans thresh, ses pannes dans vib, sa charge dans bright, et sa fiche : température + 40 dans r, dernier démarrage dans g, mémoire libre (Ko) dans ms, minutes de marche dans per
};
constexpr uint32_t MAGIC = 0x32444F50;
struct Packet { uint8_t mac[6]; int8_t rssi; Msg m; };
struct Cfg { uint8_t bright, motor, power, sleepMin; int8_t ref; uint8_t branche; } cfg = {255, 180, WIFI_POWER_8_5dBm, 5, -48, 0};   // moteur 3 V sur la pile : 180 max ; ref : signal à 1 m ; branche : les pods en charge jouent aussi (nouveau champ : toujours à la fin)

QueueHandle_t rxq;
Adafruit_NeoPixel leds(NUM_LEDS, PIN_LED, NEO_GRB + NEO_KHZ800);
Preferences prefs;
WebServer web(80);
DNSServer dns;
const uint8_t BCAST[6] = {255, 255, 255, 255, 255, 255};
bool isMaster = false, hasAdxl = false, busy = false;   // busy : une partie est en cours quelque part
uint8_t faults = 0;                                     // pannes vues par ce pod lui-même
struct Fiche { uint8_t temp, why; uint16_t ram, up; } fiche = {};   // l'état de la carte, pour la page : température + 40, dernier démarrage, mémoire libre en Ko, minutes de marche
uint16_t retard = 0;                                    // ms : le plus long tour de boucle de la dernière partie
uint8_t charge = 0;                                     // 0 : sur pile, 1 : en charge, 2 : plein
uint16_t myMv = 0;
uint32_t lastUse = 0, lastTap = 0, byeAt = 0, rebootAt = 0;
uint8_t bye = 0;                                        // message d'adieu du maître : SLEEP ou FREE

bool sieste = false;                                    // endormi sur le chargeur, réveillé une seconde par sa minuterie

uint32_t stamp() { uint32_t t = millis(); return t ? t : 1; }   // une date jamais nulle, et jamais dans le futur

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
void onRx(const esp_now_recv_info_t* info, const uint8_t* data, int len) {   // tâche Wi-Fi : on met juste en file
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
volatile bool tapped = false;
volatile uint32_t tapAt = 0;
void IRAM_ATTR onTap() { if (!tapped) { tapAt = millis(); tapped = true; } }
void clearTap() { if (hasAdxl) rd(ADXL, 0x30, 1); tapped = false; }
void initSensors() {
  hasAdxl = rd(ADXL, 0x00, 1) == 0xE5;
  if (!hasAdxl) return;
  pinMode(PIN_BLEUE, INPUT);   // la LED bleue ne sert que sans capteur
  wr(ADXL, 0x2C, 0x0D);  // 800 Hz
  wr(ADXL, 0x31, 0x0B);  // +/-16 g
  wr(ADXL, 0x1D, 40);    // seuil de frappe : 62,5 mg par unité
  wr(ADXL, 0x21, 80);    // durée max d'un choc : 50 ms
  wr(ADXL, 0x22, 0); wr(ADXL, 0x23, 0);  // pas de double tape
  wr(ADXL, 0x2A, 0x07);  // axes X, Y, Z
  wr(ADXL, 0x2F, 0x00);  // tout sur INT1
  wr(ADXL, 0x2E, 0x40);  // interruption "tap"
  wr(ADXL, 0x2D, 0x08);  // mesure
  pinMode(PIN_INT, INPUT);
  attachInterrupt(PIN_INT, onTap, RISING);
  clearTap();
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
  uint32_t e = now - anim.at, per = max<uint16_t>(anim.per, 350);   // jamais plus de 3 éclats par seconde
  uint8_t k = 255;
  if (anim.fx == CLIGNOTE) k = e % per < per / 2 ? 255 : 0;
  if (anim.fx == RESPIRE) k = 30 + 225 * abs((int32_t)(2 * (e % per)) - (int32_t)per) / per;
  if (anim.fx == BOMBE || anim.fx == DECOMPTE) {   // de plus en plus vite jusqu'à la limite
    uint32_t p = anim.ms ? 900 - 550 * min<uint32_t>(e, anim.ms) / anim.ms : 900;
    anim.phase += (now - anim.frame) * 1000 / p;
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
void report(Type t, uint16_t ms) {
  Msg m = make(t);
  m.round = litRound; m.ms = ms;
  if (isMaster) fromPod(0, m); else if (linked) sendTo(masterMac, m);
}
void podCommand(const Msg& m) {
  switch (m.type) {
    case LIGHT:
      if (hasAdxl) wr(ADXL, 0x1D, m.thresh);
      showUntil = 0;
      animate(m.r, m.g, m.b, m.fx, m.per, m.ms);
      clearTap();
      litAt = millis(); litRound = m.round; litMs = m.ms; lit = true;
      break;
    case SHOW:
      if (lit) break;
      animate(m.r, m.g, m.b, m.fx, m.per, m.ms);
      showUntil = (millis() + m.ms) | 1;
      if (m.vib) motor(200);
      break;
    case OFF: lit = false; showUntil = 0; color(0, 0, 0); break;
    case SLEEP: sleepNow(true); break;
    case FREE: unfollow(); break;             // le maître s'en va : on suivra le prochain
  }
}
void podLoop() {
  uint32_t now = millis();
  if (motorOff && (int32_t)(now - motorOff) >= 0) { analogWrite(PIN_MOTOR, 0); motorOff = 0; motorQuiet = now + 60; }
  if (showUntil && (int32_t)(now - showUntil) >= 0) { showUntil = 0; color(0, 0, 0); }
  if (anim.on && anim.fx != FIXE && now - anim.frame >= 20) draw(now);
  if (rail && darkAt && (int32_t)(now - darkAt) > 2000) railOff();
  static uint8_t drum = 0;   // tapes rapides sur un pod éteint. Trois : jouer sans téléphone. Cinq : chut…
  static uint32_t drumAt = 0;
  if (tapped) {
    uint32_t at = tapAt;
    clearTap();
    bool real = !motorOff && (int32_t)(at - motorQuiet) >= 0, alone = !isMaster && !linked && (!lastWelcome || now - lastWelcome > 10000);
    if (real) { lastUse = lastTap = now; drum = !lit && at - drumAt < 700 ? drum + 1 : 1; drumAt = at; }
    if (real && drum == 5 && !lit) { animate(0, 0, 0, ARC, 0, 0); showUntil = (now + 4000) | 1; motor(300); if (alone) { memcpy(ancien, chief, 6); unfollow(); } }   // seul : il se cherche un nouveau maître
    if (real && drum == 10 && alone) { prefs.putBool("master", true); if (!noChief(ancien)) prefs.putBytes("chef", ancien, 6); animate(0, 0, 255, TOURNE, 600, 0); showUntil = 0; rebootAt = (now + 1500) | 1; }   // dix tapes : c'est lui le maître
    if (real && drum == 20 && isMaster && !busy && !WiFi.softAPgetStationNum()) { prefs.remove("ssid"); prefs.remove("pass"); animate(255, 255, 255, TOURNE, 600, 0); showUntil = 0; rebootAt = (now + 1500) | 1; }   // mot de passe perdu
    // Ni les vibrations de notre moteur, ni un rebond juste après l'allumage ne comptent comme une frappe.
    if (lit && real && (int32_t)(at - litAt) >= 100) {
      lit = false; color(0, 0, 0); motor(80);
      report(HIT, min<uint32_t>(at - litAt, 65535));
    }
  } else if (hasAdxl && digitalRead(PIN_INT)) clearTap();   // évite un INT1 resté bloqué haut
  if (drum && (int32_t)(now - drumAt) > 700) {   // la suite de tapes est finie
    if ((drum == 3 || drum == 4) && !lit && !busy && !charge) {   // pas sur le chargeur : empiler les pods fait des chocs
      if (isMaster || linked) for (uint8_t i = isMaster ? 2 : 0; i < 3; i++) report(CHOIX, 0);   // trois fois : un message peut se perdre
      else { animate(170, 0, 255, CLIGNOTE, 700, 0); showUntil = (now + 2100) | 1; }   // violet : il ne trouve pas son maître
    }
    drum = 0;
  }
  if (lit && litMs && now - litAt >= litMs) { lit = false; color(0, 0, 0); report(MISS, 0); }
}

// ---- Partie "maître" : liste des pods ----
struct Pod { uint8_t mac[6]; uint32_t seen; uint16_t mv; int8_t near[MAX_PODS]; uint8_t faults, version, late, dumb, charge, vite; uint32_t hitAt, dumbAt, napAt; Fiche f; };   // late : sans réponse de suite ; dumb : ratés de suite, depuis dumbAt ; napAt : dernières nouvelles d'un pod endormi sur le chargeur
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
constexpr uint8_t VIVES[5] = {ROUGE, VERT, BLEU, JAUNE, VIOLET};
enum Role : uint8_t { LIBRE, BON, PIEGE, ATTENTE, ARME };   // PIEGE : ne pas taper ; ATTENTE : pas encore ; ARME : allumé sans limite

struct Slot { uint8_t role, lane, col, fx; uint16_t round, prev, lim; uint32_t at; };   // prev : signal d'attente remplacé
struct Lane { int8_t last; bool busy; uint32_t at; };   // une suite de pods par joueur
struct Game {
  bool run, played, rnd, far, cut, waveKo, sans, record;   // cut : la mèche raccourcit à chaque fois ; sans : lancé sans téléphone
  uint8_t mode, thresh, fx, col, lives, level, tick, phase, target, side, pts;   // side : joueur attendu (0 bleu, 1 orange)
  uint16_t gap, timeout, dur, per, lim, round, miss, bad, best, waves, bestWave, nt;
  uint16_t hits[2], own[2];
  uint32_t start, end, sum, next, waveAt, at;   // at : date donnée par le téléphone
  uint8_t niv;
  uint16_t branches;   // les pods qui jouent même en charge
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
void command(uint8_t id, const Msg& m) { if (id == 0) podCommand(m); else sendTo(pods[id].mac, m); }
Msg paint(Type t, uint8_t col, uint8_t fx, uint16_t per, uint16_t ms) {
  Msg m = make(t);
  m.r = RGB[col][0]; m.g = RGB[col][1]; m.b = RGB[col][2]; m.fx = fx; m.per = per; m.ms = ms;
  return m;
}
void light(uint8_t id, uint8_t role, uint8_t lane, uint8_t col, uint16_t lim, uint8_t fx) {
  Msg m = paint(LIGHT, col, fx, G.per, lim);
  m.thresh = G.thresh;
  if (!++G.round) G.round = 1;
  m.round = G.round;
  uint16_t prev = G.s[id].role == ATTENTE ? G.s[id].round : 0;
  G.s[id] = {role, lane, col, fx, G.round, prev, lim, millis()};
  command(id, m);
}
void show(uint8_t id, uint8_t col, uint16_t ms, uint8_t fx = FIXE, uint16_t per = 400, bool vib = false) {
  Msg m = paint(SHOW, col, fx, per, ms);
  m.vib = vib;
  shown[id] = {col, millis() + ms};
  command(id, m);
}
void showAll(uint8_t col, uint16_t ms, uint8_t fx = FIXE, uint16_t per = 400) {
  for (uint8_t i = 0; i < nPods; i++) if (ready(i)) show(i, col, ms, fx, per);
}
void drop(uint8_t id) { if (G.s[id].role) { G.s[id].role = LIBRE; command(id, make(OFF)); } }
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
struct __attribute__((packed)) Run { uint32_t at; uint8_t mode, info, miss, bad; uint16_t score, avg, best, hits, dur, el; };   // info : pods (5 bits), niveau (2), abandon (1)
constexpr uint16_t RUNS = 240, BLOCK = 16;   // on n'écrit que le bloc de 16 parties qui change
struct Totals { uint32_t n, hits, secs; uint16_t games[MODES]; uint32_t pod[MAX_PODS]; };
Run runs[RUNS];
Totals tot = {};
bool versus(uint8_t m) { return m == DUEL || (m >= TERRITOIRE && m <= DEGAINE); }
uint16_t points() { return G.mode == MEMOIRE ? G.level : G.mode == ETEINS || G.mode == MAINS ? G.waves : G.hits[0] + G.hits[1]; }
bool record(uint8_t mode, uint8_t info, uint16_t dur, uint16_t score) {   // mieux que toutes les parties gardées avec les mêmes réglages
  uint16_t best = 0;
  for (uint16_t i = 0; i < min<uint32_t>(tot.n, RUNS); i++) if (runs[i].mode == mode && runs[i].info == info && runs[i].dur == dur) best = max<uint16_t>(best, runs[i].score);
  return best && score > best;
}
uint32_t heure(uint32_t t = 0) {   // l'heure du téléphone : la puce la garde, même endormie. 0 : on ne sait pas
  if (t > 1700000000) { timeval v = {}; v.tv_sec = t; settimeofday(&v, nullptr); }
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
  r.dur = timed(G.mode) ? G.dur : 0; r.el = min<uint32_t>(secs, 65535);
  G.record = !quit && !versus(G.mode) && record(r.mode, r.info, r.dur, r.score);
  uint16_t k = tot.n++ % RUNS;
  runs[k] = r;
  tot.hits += hits; tot.secs += secs; tot.games[G.mode]++;
  for (uint8_t i = 0; i < MAX_PODS; i++) tot.pod[i] += G.podHits[i];
  saveRun(k); prefs.putBytes("tot", &tot, sizeof tot);
}
void loadRuns() {
  prefs.getBytes("tot", &tot, sizeof tot);
  char key[6];
  for (uint16_t b = 0; b < RUNS / BLOCK; b++) { snprintf(key, sizeof key, "j%u", b); prefs.getBytes(key, runs + b * BLOCK, BLOCK * sizeof(Run)); }
}
void clearRuns() {
  tot = {}; memset(runs, 0, sizeof runs); prefs.remove("tot");
  char key[6];
  for (uint16_t b = 0; b < RUNS / BLOCK; b++) { snprintf(key, sizeof key, "j%u", b); prefs.remove(key); }
}
uint32_t scoreAt = 0;   // partie lancée sans téléphone : quand montrer les points
void stopGame(bool quit = false) {
  bool log = G.run && (int32_t)(millis() - G.start) > 0;
  G.run = false; G.end = millis();
  for (uint8_t i = 0; i < nPods; i++) { G.s[i].role = LIBRE; if (G.use[i]) command(i, make(OFF)); }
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
    if (G.mode == DEGAINE) { point(side); return; }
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
  if (G.mode == PARCOURS && id == G.target) G.waves++;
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
uint8_t seuil = 40;                                          // force de frappe choisie sur la page
void endCheck() {   // plus rien à montrer hors partie : contrôle, choix du jeu, points
  scoreAt = 0;
  if (check.until || menu.etat) { check.until = 0; menu.etat = FERME; dropAll(); }
}
void startCheck(uint8_t thresh) {
  endCheck();
  G.thresh = seuil = thresh; G.per = 1600;
  check = {(millis() + 60000) | 1, 0, 0};
  for (uint8_t i = 0; i < nPods; i++) if (online(i)) { check.todo |= 1 << i; light(i, ARME, 0, BLANC, 0, RESPIRE); }
}
void showHealth() {   // la couleur dit le problème, le nombre de LED dit la pile
  for (uint8_t i = 0; i < nPods; i++) if (online(i)) {
    uint8_t h = health(i), bar = gauge(pods[i].mv);
    if (h & (CAPTEUR | PROGRAMME | MUET)) show(i, ROUGE, 15000, CLIGNOTE, 700);
    else if (h & (SIGNAL | COUPURE)) show(i, VIOLET, 15000, CLIGNOTE, 700);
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
void showMenu() {
  bool off = menu.jeu == NSANS;
  G.thresh = seuil; G.per = off ? 2400 : menu.jeu + 1;
  menu.etat = OUVERT; menu.at = lastUse = millis();
  light(menu.pod, ARME, 0, off ? BLANC : SANS[menu.jeu].col, 0, off ? RESPIRE : TRAITS);
}
void nextMenu() { do menu.jeu = (menu.jeu + 1) % (NSANS + 1); while (!enough(menu.jeu)); }
void openMenu(uint8_t id) {
  if (G.run || check.until || menu.etat == OUVERT || pods[id].charge || byeAt || (G.played && millis() - G.end < 3000)) return;   // juste après une partie : des tapes en trop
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
  G.thresh = seuil; G.per = a | b << 8;
  menu.etat = SCORE; menu.at = millis();
  light(menu.pod, ARME, 0, SANS[menu.jeu].col, POINTS_MS, two ? MATCH : a > NUM_LEDS ? ARC : POINTS);   // plus de 46 : la couronne déborde, arc-en-ciel
}
void fromPod(uint8_t id, const Msg& m) {
  Slot& s = G.s[id];
  pods[id].late = 0;
  if (m.type == CHOIX) { openMenu(id); return; }
  if (menu.etat) {
    if (id != menu.pod || !s.role || m.round != s.round) return;
    s.role = LIBRE;
    if (m.type != HIT) { endCheck(); return; }
    if (menu.etat == OUVERT) nextMenu();
    showMenu();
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
    G.target = VIVES[random(5)];
    showAll(G.target, 800);
    G.phase = 1; L.at = now + 1100;
    return;
  }
  int8_t p = -1;
  if (G.mode == PARCOURS) {
    for (uint8_t k = 1; k <= nPods && p < 0; k++) { uint8_t i = (L.last + k) % nPods; if (ready(i)) p = i; }
    for (uint8_t i = 0; i < nPods; i++) if (ready(i)) G.target = i;   // dernier pod du tour
  } else p = pick(L.last, G.mode == PINGPONG ? G.side : G.mode == DEGAINE ? 0 : -1);
  if (p < 0) return;
  L.last = p; L.busy = true;
  switch (G.mode) {
    case LEURRE: {
      light(p, BON, l, VERT, G.timeout, G.fx);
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
      uint8_t n = 0, from = random(5);
      for (uint8_t k = 0; k < 5 && n < 3; k++) {
        uint8_t c = VIVES[(from + k) % 5];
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
  if (timed(G.mode) && now - G.start >= G.dur * 1000UL) {
    countOwners();
    if (G.mode == DUEL) finishDuel(G.hits[0], G.hits[1]);
    else if (G.mode == TERRITOIRE) finishDuel(G.own[0], G.own[1]);
    else finish(VERT);
    return;
  }
  for (uint8_t i = 0; i < nPods && G.run; i++) {   // pod muet (éteint, hors de portée) : on passe au suivant
    Slot& s = G.s[i];
    if (s.role && s.lim && now - s.at > s.lim + 500UL) { if (pods[i].late < 255) pods[i].late++; command(i, make(OFF)); onMiss(i); }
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
      for (uint8_t l = 0; l < (G.mode == DUEL ? 2 : 1); l++) {
        if (!G.lane[l].busy) { if ((int32_t)(now - G.lane[l].at) >= 0) spawn(l); }
        else if ((G.mode == DEPART || G.mode == DEGAINE) && (int32_t)(now - G.next) >= 0)
          for (uint8_t i = 0; i < nPods; i++) if (G.s[i].role == ATTENTE) light(i, BON, l, VERT, G.timeout, FIXE);
      }
  }
}

// ---- Partie "maître" : radio et page ----
uint32_t otherAt = 0;   // un autre jeu de pods est allumé tout près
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
  if (p.m.type == HELLO) {
    if (!noChief(p.m.chief) && memcmp(p.m.chief, chief, 6)) { otherAt = stamp(); return; }   // il obéit à un autre maître
    if (i == nPods) {
      if (nPods == MAX_PODS) return;
      memcpy(pods[i].mac, p.mac, 6);
      addPeer(p.mac);
      nPods++;
      savePods();
    }
    pods[i].seen = stamp(); pods[i].mv = p.m.mv; pods[i].faults = p.m.vib; pods[i].version = p.m.thresh; pods[i].charge = p.m.bright; pods[i].f = {p.m.r, p.m.g, p.m.ms, p.m.per};
    memcpy(pods[i].near, p.m.near, MAX_PODS);
    hear(i, p.rssi);
    Msg w = make(WELCOME);
    w.round = G.s[i].role ? G.s[i].round : 0; w.fx = G.run;
    w.id = i; w.bright = cfg.bright; w.motor = cfg.motor; w.power = cfg.power; w.sleepMin = cfg.sleepMin;
    sendTo(p.mac, w);
    Slot& s = G.s[i];   // pod redémarré en pleine partie : on le rallume
    if (G.run && s.role == ARME && p.m.round != s.round && millis() - s.at > 1500) light(i, ARME, s.lane, s.col, 0, s.fx);
  } else if (i < nPods && (p.m.type == HIT || p.m.type == MISS || p.m.type == CHOIX)) {
    pods[i].seen = stamp();
    fromPod(i, p.m);
  }
}
long arg(const char* n, long lo, long hi) { return constrain(web.arg(n).toInt(), lo, hi); }
void answer(int code, const char* text) { web.send(code, "text/plain; charset=utf-8", text); }
bool plain(const String& s) {   // caractères simples : pas de guillemet ni d'accent
  for (size_t i = 0; i < s.length(); i++) if (s[i] < 32 || s[i] > 126 || s[i] == '"' || s[i] == '\\') return false;
  return true;
}
void sendCarte() {   // la fiche de chaque carte, et celle du maître en détail
  static uint32_t size = 0;
  if (!size && !G.run) size = ESP.getSketchSize();   // un peu long : une seule fois, jamais pendant une partie
  auto kv = [](const char* k, long v) { return String(",\"") + k + "\":" + v; };
  lastUse = millis();
  String s = "{\"date\":\"" __DATE__ "\",\"puce\":\"" + String(ESP.getChipModel()) + "\"";
  s.reserve(1800);
  s += kv("rev", ESP.getChipRevision()) + kv("mhz", ESP.getCpuFreqMHz()) + kv("flash", ESP.getFlashChipSize()) + kv("prog", size) + kv("place", ESP.getFreeSketchSpace()) + kv("ram", ESP.getFreeHeap()) + kv("min", ESP.getMinFreeHeap()) + kv("tot", ESP.getHeapSize()) +
    kv("s", millis() / 1000) + kv("canal", CHANNEL) + kv("tels", WiFi.softAPgetStationNum()) + kv("retard", retard) + ",\"pods\":[";
  for (uint8_t i = 0; i < nPods; i++) {
    const uint8_t* m = i ? pods[i].mac : chief;
    char mac[18];
    snprintf(mac, sizeof mac, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    s += String(i ? ",{" : "{") + "\"mac\":\"" + mac + "\"" + kv("v", pods[i].version) + kv("t", pods[i].f.temp ? pods[i].f.temp - 40 : -99) + kv("why", pods[i].f.why) + kv("ram", pods[i].f.ram) + kv("up", pods[i].f.up) + "}";
  }
  web.send(200, "application/json", s + "]}");
}
void sendState() {
  uint32_t now = millis(), hits = G.mode == MEMOIRE || G.mode == TERRITOIRE ? 0 : G.hits[0] + G.hits[1];
  lastUse = now;   // une page ouverte garde le maître éveillé
  if (G.run && G.mode == TERRITOIRE) countOwners();
  int32_t before = G.run ? G.start - now : 0;
  uint32_t el = !G.played || before > 0 ? 0 : ((G.run ? now : G.end) - G.start) / 1000;
  auto kv = [](const char* k, long v) { return String(",\"") + k + "\":" + v; };
  String s = "{\"run\":" + String(G.run ? "true" : "false") + ",\"played\":" + (G.played ? "true" : "false");
  s.reserve(3000);
  s += kv("menu", menu.etat == OUVERT ? menu.jeu + 1 : 0) + kv("gid", G.start) + kv("mode", G.mode) + kv("pre", before > 0 ? (before - 1) / 1000 + 1 : 0) + kv("dur", timed(G.mode) ? G.dur : 0) + kv("el", el);
  s += kv("a", G.hits[0]) + kv("b", G.hits[1]) + kv("oa", G.own[0]) + kv("ob", G.own[1]) + kv("miss", G.miss) + kv("bad", G.bad);
  s += kv("avg", hits ? G.sum / hits : 0) + kv("best", G.best) + kv("lives", G.lives) + kv("level", G.level) + kv("waves", G.waves) + kv("bw", G.bestWave) + kv("ph", G.phase) + kv("side", G.side) + kv("pts", G.pts) + kv("lim", G.lim) + kv("per", G.per);
  s += ",\"t\":[";
  uint16_t from = arg("k", 0, 240);
  for (uint16_t i = from; i < G.nt; i++) s += String(i > from ? "," : "") + G.times[i];
  wifi_sta_list_t tel = {};
  esp_wifi_ap_get_sta_list(&tel);
  int8_t rssi = 0;
  for (int i = 0; i < tel.num; i++) if (!rssi || tel.sta[i].rssi > rssi) rssi = tel.sta[i].rssi;
  s += "]" + kv("ctl", check.until ? check.todo : 0) + kv("tel", rssi) + kv("lum", cfg.bright) + kv("vib", cfg.motor) + kv("pow", cfg.power) + kv("veille", cfg.sleepMin) + kv("chj", cfg.branche) + kv("autre", otherAt && (int32_t)(now - otherAt) < 5000) + ",\"ssid\":\"" + ssid + "\",\"pods\":[";
  for (uint8_t i = 0; i < nPods; i++) {
    Slot& p = G.s[i];
    bool sig = !p.role && (int32_t)(shown[i].until - now) > 0;
    s += String(i ? ",{" : "{") + "\"id\":" + i + ",\"on\":" + (online(i) ? "true" : "false") + kv("mv", pods[i].mv) + kv("ch", online(i) || napping(i) ? pods[i].charge : 0) + kv("v", pods[i].vite) + kv("z", !online(i) && napping(i)) + kv("rssi", near[i]) + kv("use", G.use[i]) + kv("camp", G.camp[i]) +
      kv("c", p.role ? p.col : sig ? shown[i].col : 0) + kv("f", p.role ? p.fx : 0) + kv("l", p.role ? p.lim : 0) + kv("e", p.role ? now - p.at : 0) +
      kv("pb", online(i) ? health(i) : 0) + kv("ok", check.ok >> i & 1) + kv("h", G.podHits[i]) + kv("m", G.podHits[i] ? G.podSum[i] / G.podHits[i] : 0) + "}";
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
  web.send(200, "application/json", s + "}");
}
void sendStats() {
  heure(strtoul(web.arg("t").c_str(), nullptr, 10));
  uint16_t n = min<uint32_t>(tot.n, RUNS);
  String s;
  s.reserve(500 + n * 56);
  s = "{\"n\":" + String(tot.n) + ",\"hits\":" + tot.hits + ",\"secs\":" + tot.secs + ",\"games\":[";
  for (uint8_t i = 0; i < MODES; i++) s += String(i ? "," : "") + tot.games[i];
  s += "],\"pod\":[";
  for (uint8_t i = 0; i < nPods; i++) s += String(i ? "," : "") + tot.pod[i];
  s += "],\"r\":[";
  char b[90];
  for (uint16_t i = 0; i < n; i++) {   // de la plus ancienne à la plus récente
    const Run& r = runs[(tot.n - n + i) % RUNS];
    snprintf(b, sizeof b, "%s[%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]", i ? "," : "", (unsigned long)r.at, r.mode, r.info & 31, r.info >> 5 & 3, r.info >> 7, r.score, r.avg, r.best, r.hits, r.miss, r.bad, r.dur, r.el);
    s += b;
  }
  web.send(200, "application/json", s + "]}");
}
void begin(uint8_t mode, const bool* use) {   // remet tout à zéro et lance le compte à rebours ; les réglages du jeu suivent
  if (G.run) stopGame(true);
  endCheck();
  uint16_t round = G.round;
  uint8_t n = 0, k = 0;
  G = {};
  G.round = round; memcpy(G.use, use, sizeof G.use);
  G.mode = mode; G.lives = 3; G.niv = 1; G.per = 700; G.thresh = seuil;
  G.branches = cfg.branche ? 0xFFFF : 0;
  for (uint8_t i = 0; i < nPods; i++) { n += use[i]; if (use[i] && pods[i].charge) G.branches |= 1 << i; }   // choisi alors qu'il chargeait : il joue branché
  for (uint8_t i = 0; i < nPods; i++) if (use[i]) G.camp[i] = k++ >= (n + 1) / 2;   // première moitié : bleus ; seconde : orange
  if (turns(mode)) G.side = random(2);
  G.start = millis() + 3000; G.next = G.start;
  for (Lane& l : G.lane) { l.last = -1; l.at = G.start; }
  G.run = G.played = true;
}
void startGame() {
  uint8_t mode = arg("mode", 0, MODES - 1), n = 0;
  long mask = arg("pods", 0, 0xFFFF), quand = cfg.branche ? 0xFFFF : arg("br", 0, 0xFFFF);   // br : les pods qu'on veut faire jouer même en charge
  bool use[MAX_PODS] = {}, cote = false;
  for (uint8_t i = 0; i < nPods; i++) if (online(i) && mask >> i & 1) {
    if (pods[i].charge && !(quand >> i & 1)) cote = true; else { use[i] = true; n++; }
  }
  if (n < MIN_PODS[mode]) { answer(409, (String("Ce jeu demande au moins ") + MIN_PODS[mode] + (MIN_PODS[mode] > 1 ? " pods allumés." : " pod allumé.") + (cote ? " Ceux en charge restent de côté." : "")).c_str()); return; }
  seuil = arg("th", 16, 200);
  begin(mode, use);
  G.dur = arg("dur", 5, 600); G.gap = arg("gap", 200, 5000); G.rnd = arg("rnd", 0, 1); G.far = arg("far", 0, 1);
  G.lim = G.timeout = arg("to", 500, 20000);
  G.fx = mode == MECHE ? arg("fx", SABLIER, DECOMPTE) : arg("fx", FIXE, SABLIER); G.cut = arg("cut", 0, 1); G.per = arg("per", 350, 3000); G.col = arg("col", ROUGE, JAUNE);
  if (mode == MECHE && G.fx != SABLIER && G.fx != BOMBE) G.fx = DECOMPTE;
  G.at = heure(strtoul(web.arg("t").c_str(), nullptr, 10)); G.niv = arg("niv", 0, 3); G.pts = arg("pts", 1, 30);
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
  if (menu.etat == SCORE && now - menu.at > POINTS_MS + 1000UL) endCheck();   // le message de fin s'est perdu
  if (menu.etat != OUVERT || now - menu.at < CHOIX_MS) return;
  const uint8_t jeu = menu.jeu;   // plus de tape : c'est parti
  if (jeu == NSANS) { allOff(); return; }
  bool use[MAX_PODS] = {};
  for (uint8_t i = 0; i < nPods; i++) use[i] = plays(i);
  if (!enough(jeu)) { endCheck(); return; }   // des pods se sont éteints entre-temps
  const Sans& j = SANS[jeu];
  begin(j.mode, use);
  G.sans = true; G.dur = j.dur; G.gap = 400; G.lim = G.timeout = j.to; G.fx = j.fx; G.col = j.col; G.at = heure();
}
uint8_t updating = 0;   // 1 : le fichier arrive, 2 : il est bon
void initMaster() {
  nPods = 1;
  uint8_t macs[MAX_PODS * 6];
  size_t known = prefs.getBytes("macs", macs, (MAX_PODS - 1) * 6) / 6;
  for (size_t i = 0; i < known; i++) { memcpy(pods[nPods].mac, macs + i * 6, 6); addPeer(pods[nPods++].mac); }
  WiFi.softAPmacAddress(chief);
  loadRuns();
  dns.start(53, "*", WiFi.softAPIP());
  web.on("/", [] { web.sendHeader("Cache-Control", "no-store"); web.sendHeader("Content-Encoding", "gzip"); web.send_P(200, "text/html; charset=utf-8", (const char*)PAGE, sizeof PAGE); });
  web.on("/state", sendState);
  web.on("/carte", sendCarte);
  web.on("/start", startGame);
  web.on("/stop", [] { if (G.run) { countOwners(); stopGame(true); } answer(200, "ok"); });
  web.on("/stats", sendStats);
  web.on("/raz", [] { clearRuns(); answer(200, "ok"); });
  web.on("/find", [] {
    long i = web.arg("id").toInt();
    if (i >= 0 && i < nPods && !G.run) { endCheck(); show(i, BLANC, 6000, CLIGNOTE, 400, true); }
    answer(200, "ok");
  });
  web.on("/sante", [] { if (!G.run) { endCheck(); showHealth(); } answer(200, "ok"); });
  web.on("/couleurs", [] { if (!G.run) { endCheck(); showColors(); } answer(200, "ok"); });
  web.on("/controle", [] {
    if (G.run) { answer(409, "Arrête d'abord la partie."); return; }
    if (arg("fin", 0, 1)) endCheck(); else startCheck(arg("th", 16, 200));
    answer(200, "ok");
  });
  web.on("/test", [] {   // essayer une lumière sur tous les pods
    for (uint8_t i = 0; i < nPods && !G.run; i++) if (online(i)) show(i, arg("col", BLANC, JAUNE), 3000, arg("fx", FIXE, SABLIER), arg("per", 350, 3000));
    answer(200, "ok");
  });
  web.on("/disco", [] {
    for (uint8_t i = 0; i < nPods && !G.run; i++) if (online(i)) { show(i, NOIR, 6000, ARC); shown[i].col = COLS; }
    answer(200, "ok");
  });
  web.on("/camps", [] {   // montre qui a quel pod, le temps de les placer
    long mask = arg("pods", 0, 0xFFFF);
    uint8_t n = 0, k = 0;
    for (uint8_t i = 0; i < nPods; i++) n += online(i) && (mask >> i & 1);
    for (uint8_t i = 0; i < nPods && !G.run; i++) if (online(i) && mask >> i & 1) show(i, team(k++ >= (n + 1) / 2), 15000);
    answer(200, "ok");
  });
  web.on("/set", [] {
    long p = web.arg("pow").toInt();
    applyCfg(arg("lum", 10, 255), arg("vib", 0, 180), p == WIFI_POWER_13dBm || p == WIFI_POWER_17dBm ? p : WIFI_POWER_8_5dBm, arg("veille", 1, 60));
    cfg.branche = arg("ch", 0, 1);
    prefs.putBytes("cfg", &cfg, sizeof cfg);
    answer(200, "ok");
  });
  web.on("/metre", [] {   // pods posés à 1 m du maître : on retient ce signal
    int32_t sum = 0, n = 0;
    for (uint8_t i = 1; i < nPods; i++) if (online(i) && near[i]) { sum += between(0, i); n++; }
    if (!n) { answer(409, "Allume au moins un autre pod."); return; }
    cfg.ref = sum / n - (cfg.power - WIFI_POWER_8_5dBm) / 4;   // ramené à la portée normale
    prefs.putBytes("cfg", &cfg, sizeof cfg);
    answer(200, "ok");
  });
  web.on("/wifi", [] {
    String n = web.arg("ssid"), k = web.arg("pass");
    if (!n.length() || n.length() > 32 || k.length() < 8 || k.length() > 63 || !plain(n) || !plain(k)) { answer(400, "Nom de 1 à 32 caractères, mot de passe de 8 à 63, sans accent ni guillemet."); return; }
    prefs.putString("ssid", n); prefs.putString("pass", k);
    answer(200, "ok");
    rebootAt = (millis() + 800) | 1;
  });
  web.on("/qr", [] { web.send(200, "application/json", String("{\"n\":\"") + ssid + "\",\"k\":\"" + pass + "\"}"); });   // pour le code à scanner
  web.on("/dodo", [] { allOff(); answer(200, "ok"); });
  web.on("/simple", [] {   // ce pod rend sa couronne et libère les autres
    if (G.run) { answer(409, "Arrête d'abord la partie."); return; }
    endCheck();
    prefs.putBool("master", false);
    answer(200, "ok");
    bye = FREE; byeAt = (millis() + 1500) | 1;
  });
  web.on("/maj", HTTP_POST, [] {   // nouveau programme, sans ouvrir le boîtier
    bool ok = updating == 2 && !Update.hasError();
    answer(ok ? 200 : 409, ok ? "ok" : updating ? "Ce fichier ne va pas. Prends mise_a_jour.bin." : "Tape d'abord sur le pod maître, puis recommence dans la minute.");
    updating = 0;
    if (ok) rebootAt = (millis() + 800) | 1;
  }, [] {
    HTTPUpload& u = web.upload();
    if (u.status == UPLOAD_FILE_START) {   // une tape sur le pod prouve qu'on l'a en main
      if (Update.isRunning()) Update.abort();
      updating = lastTap && millis() - lastTap < 60000 && !G.run && Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (u.status == UPLOAD_FILE_WRITE && updating) Update.write(u.buf, u.currentSize);
    else if (u.status == UPLOAD_FILE_END && updating && Update.end(true)) updating = 2;
    lastUse = millis();
  });
  web.on("/forget", [] {   // oublie les pods absents
    if (G.run) { answer(409, "Arrête d'abord la partie."); return; }
    endCheck();
    uint8_t n = 1;
    memset(near, 0, sizeof near);
    for (uint8_t i = 1; i < nPods; i++) if (online(i)) { tot.pod[n] = tot.pod[i]; pods[n++] = pods[i]; } else esp_now_del_peer(pods[i].mac);
    for (uint8_t i = n; i < MAX_PODS; i++) tot.pod[i] = 0;
    prefs.putBytes("tot", &tot, sizeof tot);
    nPods = n; G = {}; savePods();
    answer(200, "ok");
  });
  web.onNotFound([] { web.sendHeader("Location", "http://192.168.4.1/"); web.send(302, "text/plain", ""); });
  web.begin();
}

// ---- Veille : une frappe ou le chargeur réveille le pod (seules les broches 0 à 5 du C3 savent le faire) ----
void sleepNow(bool travel) {   // travel : il faut deux tapes rapides, pour ne pas se réveiller dans un sac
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
  static uint8_t cherche = 0;   // un capteur absent fait attendre 50 ms : en partie, on ne le cherche que toutes les 5 s
  if (hasAdxl || !busy || ++cherche >= 5) { cherche = 0; if ((rd(ADXL, 0x00, 1) == 0xE5) != hasAdxl) initSensors(); }   // fil débranché, ou rebranché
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
  for (uint8_t i = meute.n; i--;) if (now - vuAt[i] > 3 * SIESTE_MS) forget(i);
  vite(c == 1 && (int32_t)(now - appelAt) >= 0 && myTurn());
  bool low = !charge && myMv && myMv < LOW_MV + (faults & PILE ? 60 : 0);   // 60 mV de marge pour ne pas hésiter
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
  if (!look || now - look >= 1000) {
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
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  if (sieste && digitalRead(PIN_INT)) sieste = false;   // tapé juste à cet instant : on se réveille pour de bon
  initSensors();
  esp_reset_reason_t why = esp_reset_reason();
  fiche.why = why;
  if (why == ESP_RST_BROWNOUT || why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT) faults |= COUPURE;
  rxq = xQueueCreate(32, sizeof(Packet));

  if (isMaster && !sieste) { WiFi.mode(WIFI_AP); WiFi.softAP(ssid.c_str(), pass.c_str(), CHANNEL); }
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
}
void loop() {
  if (sieste) { napLoop(); return; }
  static uint32_t lastHello = 0, bootDown = 0, bootUp = 0, tour = 0;
  uint32_t now = millis();
  static bool jeu = false;
  if (G.run && !jeu) retard = 0; else if (G.run && now - tour > retard) retard = now - tour;
  jeu = G.run; tour = now;
  podLoop();
  Packet p;
  while (xQueueReceive(rxq, &p, 0)) {
    if (isMaster) { masterRx(p); continue; }
    if (p.m.type == WATT) { hearCharge(p.m, true); continue; }
    if (p.m.type == HELLO) { hear(p.m.id, p.m.id ? p.rssi : 0); continue; }   // un autre pod appelle : on note sa force
    if (p.m.type == WELCOME) {
      if (noChief(chief)) follow(p.mac); else if (memcmp(chief, p.mac, 6)) continue;   // ce n'est pas mon maître
      if (linked && memcmp(masterMac, p.mac, 6)) continue;
      if (!linked) { memcpy(masterMac, p.mac, 6); addPeer(p.mac); linked = true; Serial.printf("Lie, pod %u\n", p.m.id + 1); }
      lastWelcome = lastUse = millis(); myId = p.m.id; busy = p.m.fx;
      if (lit && p.m.round != litRound) { lit = false; color(0, 0, 0); }   // le maître ne nous attend plus : un message s'est perdu
      hear(0, p.rssi);
      applyCfg(p.m.bright, p.m.motor, p.m.power, p.m.sleepMin);
    } else if (linked && !memcmp(masterMac, p.mac, 6)) podCommand(p.m);
  }
  if (now - lastHello >= 1000) {
    lastHello = now;
    checkSelf(now);
    forgetSilent();
    if (isMaster) { sendTo(BCAST, make(MAITRE)); pods[0].mv = myMv; pods[0].faults = faults; pods[0].version = VERSION; pods[0].charge = charge; pods[0].vite = meute.vite; pods[0].f = fiche; busy = G.run; }
    else { Msg h = make(HELLO); h.mv = myMv; h.vib = faults; h.thresh = VERSION; h.bright = charge; h.r = fiche.temp; h.g = fiche.why; h.ms = fiche.ram; h.per = fiche.up; memcpy(h.chief, chief, 6); h.round = lit ? litRound : 0; h.id = linked ? myId : 0; memcpy(h.near, near, MAX_PODS); sendTo(BCAST, h); }
  }
  if (replyAt && (int32_t)(now - replyAt) >= 0) { replyAt = 0; sayCharge(false); }
  if (linked && millis() - lastWelcome > OFFLINE_MS) { esp_now_del_peer(masterMac); linked = false; }
  if (check.until && (int32_t)(now - check.until) >= 0) endCheck();
  if (isMaster) { gameLoop(); menuLoop(); dns.processNextRequest(); web.handleClient(); }

  if (digitalRead(PIN_BOOT)) { if (bootDown) bootUp = now; bootDown = 0; }
  else if (!bootDown) { bootDown = now | 1; if (!hasAdxl && now - bootUp > 30) { tapAt = now; tapped = true; } }   // sans capteur, BOOT remplace la tape ; 30 ms : un bouton rebondit
  else if (now - bootDown > 3000) {
    prefs.putBool("master", !isMaster);
    prefs.remove("chef");                         // choix voulu : il ne rendra pas sa place
    prefs.remove("ssid"); prefs.remove("pass");   // mot de passe oublié : BOOT remet le Wi-Fi d'origine
    color(255, 255, 255);
    while (!digitalRead(PIN_BOOT)) delay(10);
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
  delay(1);
}
