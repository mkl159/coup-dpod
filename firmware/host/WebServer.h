#pragma once
#define HTTP_POST 1
enum{UPLOAD_FILE_START,UPLOAD_FILE_WRITE,UPLOAD_FILE_END};struct HTTPUpload{int status;uint8_t buf[64];size_t currentSize;};
struct WebServer{HTTPUpload up;std::function<void()>charg;HTTPUpload& upload(){return up;}void on(const char*p,int,std::function<void()>f,std::function<void()>u){h[p]=f;charg=u;}
std::map<std::string,std::function<void()>>h;std::map<std::string,std::string>a;WebServer(int){}
void on(const char*p,std::function<void()>f){h[p]=f;}void onNotFound(std::function<void()>){}String arg(const char*n){return String(a[n]);}
void send(int c,const char*,const std::string&b){js_web(c,b.data(),b.size());}void send_P(int c,const char*,const char*b,size_t n){js_web(c,b,n);}void sendHeader(const char*,const char*){}void begin(){}void handleClient(){}};
