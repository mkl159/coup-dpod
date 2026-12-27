#pragma once
struct Preferences{void begin(const char*){}
bool getBool(const char*k,bool d){uint8_t v;return js_get(k,&v,1)==1?v:d;}void putBool(const char*k,bool v){uint8_t b=v;js_put(k,&b,1);}
size_t getBytes(const char*k,void*p,size_t n){int r=js_get(k,p,n);return r>0?r:0;}void putBytes(const char*k,const void*p,size_t n){js_put(k,p,n);}
String getString(const char*k,const String&d){char b[80];int r=js_get(k,b,80);return r<0?d:String(Texte(b,r));}void putString(const char*k,const String&v){js_put(k,v.data(),v.size());}
void remove(const char*k){js_put(k,nullptr,-1);} size_t freeEntries(){return 321;}};
