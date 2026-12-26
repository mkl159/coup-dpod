#pragma once
extern int capteurOk;
struct WireT{int n=0,k=0,reg=0;void begin(int,int,int){}void beginTransmission(int){k=0;}void write(int v){if(k++==0)reg=v;else if(reg==0x2E)deuxTapes=v==0x20;}int endTransmission(bool=true){return 0;}void requestFrom(int,int){n=1;}bool available(){return n>0;}int read(){n--;return capteurOk?0xE5:0;}};extern WireT Wire;
