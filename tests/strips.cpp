#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <cstring>
constexpr int Width=320,Height=240;
namespace lgfx { using rgb565_t=uint16_t; }
bool drawing=false,showingNetwork=false,asleep=false,screenOff=false,touchDown=false;
struct {bool active=true;} sharing;
void refreshSharingBanner(){}
struct {
 void readRect(int x,int y,int w,int h,uint16_t *dst){
   assert(x==0 && y>=0 && y+h<=Height && w==Width);
   for(int i=0;i<w*h;i++)dst[i]=(y*w+i)%65536;
 }
} display;
struct Socket{
 std::vector<uint8_t> data;
 bool partial=false;
 size_t write(uint8_t *p,size_t n){
    data.insert(data.end(),p,p+n);
    return partial?n-1:n;
 }
} socketMock;
struct HTTPClient{
 Socket *_client=&socketMock;
 void addHeader(const char *k,const char *v){assert(!strcmp(k,"Content-Length") && !strcmp(v,"153600"));}
 bool connect(){return true;}
 bool sendHeader(const char *method){return !strcmp(method,"POST");}
 int handleHeaderResponse(){return 204;}
};
bool *interruptCapture=nullptr;
void serviceDuringNetwork(){
 if(interruptCapture && socketMock.data.size()>=10240)*interruptCapture=true;
}
struct {
 template<typename Operation>void run(Operation op,void (*service)()){op();service();}
} networkWait;
// INSERT UPLOADER
int main(){
 ScreenUpload http;
 assert(http.sendPanel()==204);
 const auto &bytes=socketMock.data;
 assert(bytes.size()==153600);
 for(int i=0;i<Width*Height;i++)assert((bytes[2*i]+256*bytes[2*i+1])==(i%65536));
 for(bool *flag:{&drawing,&showingNetwork,&asleep,&screenOff,&touchDown}){
   socketMock.data.clear();interruptCapture=flag;
   assert(http.sendPanel()<0 && bytes.size()==10240);
   *flag=false;
 }
 interruptCapture=nullptr;socketMock.data.clear();
 socketMock.partial=true;assert(http.sendPanel()<0 && bytes.size()==10240);
}
