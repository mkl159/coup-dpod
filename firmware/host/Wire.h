#pragma once
// Faux bus I2C avec un faux ADXL345 : il garde ses réglages, sent la gravité, le vibreur et les chocs.
extern int capteurOk,moteurOn,casse;   // casse : 1 le vibreur ne tourne pas, 2 les LED ne s'allument pas, 4 le capteur dit n'importe quoi
struct WireT{int n=0,k=0,reg=0,r2E=0,r2D=0,r38=0,r1D=40,pic=0,v[3]={};uint32_t lu=0;void begin(int,int,int){}void end(){}void setTimeOut(int){}void beginTransmission(int){k=0;}
void write(int x){if(k++==0)reg=x;else if(!capteurOk)return;else if(reg==0x2E){r2E=x;deuxTapes=x==0x20;}else if(reg==0x2D)r2D=x;else if(reg==0x38){if(!r38)pic=0;r38=x;}else if(reg==0x1D)r1D=x;}
int endTransmission(bool=true){return capteurOk?0:2;}bool available(){return n>0;}
int requestFrom(int,int q){n=q;if(reg==0x32){const int a=moteurOn&&!(casse&1)?60:2;for(int&x:v)x=(int)(js_rnd()%(2*a+1))-a;v[2]+=casse&4?20:256;if(pic){v[2]=pic*10/39;pic=0;}}return capteurOk?q:0;}
int read(){n--;if(!capteurOk)return 0;if(reg==0x32){const int i=5-n;return v[i/2]>>(i&1?8:0)&255;}if(reg==0x39){const uint32_t t=js_now(),d=t-lu;lu=t;return r38&0x80?(int)(d>31?32:d+1):0;}return reg==0x2E?r2E:reg==0x2D?r2D:0xE5;}};extern WireT Wire;
