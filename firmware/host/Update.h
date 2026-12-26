#pragma once
#define UPDATE_SIZE_UNKNOWN 0
struct UpdateT{int n=0;bool on=false,bon=false;bool isRunning(){return on;}void abort(){on=false;}bool begin(int){on=true;n=0;bon=false;return true;}size_t write(uint8_t*b,size_t k){if(!n)bon=b[0]==0xE9;n+=k;return k;}bool end(bool){on=false;return bon;}bool hasError(){return !bon;}};inline UpdateT Update;
