#include <cassert>
#include <ctime>
#include <cstring>
#include <string>
#include <cstdint>
#include <cstdlib>
struct String:std::string{
 using std::string::string;
 String()=default;
 explicit String(int n):std::string(std::to_string(n)){}
 bool isEmpty()const{return empty();}
 bool startsWith(const char*s)const{return find(s)==0;}
};
#include "Sharing.h"
Sharing sharing;
#include "Inbox.h"
#include "Gift.h"
Inbox inbox;
bool remoteGreeting=false,remotePreview=false,remoteInput=false;
uint32_t viewGeneration=1;
constexpr int FrameSize=153601,OptionsSize=5,SlideSize=117600,TitleSize=26400,GifFrameSize=38400,TitleFlag=8,WL_CONNECTED=1;
int responseSize=FrameSize+OptionsSize,requestedIndex=0;
bool truncated=false;
struct File { operator bool(){return true;} int size(){return responseSize;} void close(){} };
struct {void remove(const char*){} int totalBytes(){return 917504;} int usedBytes(){return 500000;}
 File open(const char*,const char*){return File{};}}LittleFS;
struct {int status(){return WL_CONNECTED;}}WiFi;
struct NetworkClientSecure{};
struct HTTPClient {
 void addHeader(const std::string &k,const String &v){if(k=="X-Message")requestedIndex=std::stoi(v);}
 int getSize(){return responseSize;}
};
bool connectRequest(HTTPClient&,NetworkClientSecure&,const char*){return true;}
int getResponse(HTTPClient&){return 200;}
int downloadTo(HTTPClient&,File&){return responseSize-int(truncated);}
bool validFrameSize(int size){return size>=FrameSize;}
bool readFrameOptions(File&,int,int,uint8_t *meta){meta[0]=1;return true;}
const char HistoryFile[]="/history.frame";
constexpr int EnvelopeFlag=1;
uint32_t tick=1000,lastInteraction=0,nextCapture=0,wakeUntil=0,networkShownAt=0;
uint32_t millis(){return tick;}
time_t simulated=20000LL*86400;
#define time(x) simulated
long localDay(time_t now=simulated){return now/86400;}
int localHour(){return simulated/3600%24;}
bool asleep=false,screenOff=false,viewingHome=false,viewingGallery=false,revealed=false,touchDown=false,
 homeWifiVisible=false,showingNetwork=false,queued=false,drawing=false,lightUnread=false;
int greetingKind=0,previousGreetingPeriod=0,options=0,gridPage=-1,nextTile=0,galleryIndex=0,galleryCount=2,slideCount=1,slide=0;
long previousGreetingDay=-1,greetingDay=-1,morningDismissed=-1,nightDismissed=-1,renderedDay=0,targetDay=0,reunionEpoch=0;
uint64_t unreadPhotos=0,galleryFavs=0;
String currentEtag="message1",pendingOpened,lastHeart,pendingHeart,lightMode="auto";
constexpr int Width=320,Height=240,BackButtonX=274,BackButtonY=215,Tiles=12,AnimationFlag=4,ImportantFlag=16;
constexpr int LightRedPin=23,LightGreenPin=22,LightAmberPin=27,Backlight=21,HIGH=1,LOW=0;
int pins[40]={};
void digitalWrite(int pin,int value){pins[pin]=value;}
struct Mock{
 template<typename... A>void println(A...){}
 template<typename... A>void putString(A...){}
 template<typename... A>void putLong(A...){}
 template<typename... A>void putULong64(A...){}
 void fillScreen(int){}
}settings,Serial,display;
void drawGreeting(){} void drawGalleryHeart(){}
void drawControls(){} void openPad(){drawing=true;} String badge;
void padButton(int,int,int,const char* label){badge=label;}
void showNetworkName(){showingNetwork=true;}
void landingScreen(const char*,bool){homeWifiVisible=true;}
bool isGalleryActive(){return viewingGallery;}
void showGrid(int i){gridPage=i;}
bool drawGalleryPhoto(int){return true;}
String lastPaint;
bool paintSlide(const char*why){lastPaint=why;homeWifiVisible=viewingHome;return true;}
// INSERT FIRMWARE
void at(int day,int h,int m){simulated=(20000LL+day)*86400+h*3600+m*60;updateScreenTime();}
void tap(int x,int y){handleGesture(x,y,0,0);}
int main(){
 const String noel="\"8e4f6f3f-8167-405e-a98c-a58149877fbf\"";
 assert(christmasGift(noel,false));
 assert(!christmasGift(noel,true));
 assert(!christmasGift(currentEtag,false));

 at(0,21,0);assert(greetingKind==2);
 tap(100,100);assert(!greetingKind);
 at(1,0,0);assert(!greetingKind);
 at(1,5,29);assert(!greetingKind);
 at(1,5,30);assert(greetingKind==1);
 at(1,11,0);assert(!greetingKind);
 lightUnread=true;updateTrafficLight();assert(pins[22]);
 options=16;updateTrafficLight();assert(pins[23]&&!pins[22]);
 tick+=501;updateTrafficLight();assert(!pins[23]);
 options=0;
 tap(150,150);assert(revealed && pendingOpened==currentEtag);
 tap(291,21);assert(pendingHeart==currentEtag);
 tap(300,227);assert(viewingHome);
 tap(263,210);assert(!viewingHome && lastPaint=="reopen" && revealed && currentEtag=="message1");
 tick+=299999;updateIdleHome();assert(!viewingHome);
 ++tick;updateIdleHome();assert(viewingHome);
 tap(50,210);assert(asleep);
 tap(280,210);assert(!asleep && viewingHome);
 sharing.offer("12345678-1234-1234-1234-123456789012",tick);
 assert(sharing.active);
 refreshSharingBanner();assert(badge=="En vivo - Parar");
 tap(150,20);assert(!sharing.active && sharing.id.isEmpty());
 sharing.offer("12345678-1234-1234-1234-123456789012",tick);
 assert(!sharing.active);
 sharing.offer("12345678-1234-1234-1234-123456789013",tick);
 assert(sharing.active);
 tap(260,210);refreshSharingBanner();assert(badge=="En vivo");
 tap(95,20);assert(!sharing.active && !drawing && !viewingHome);
 tap(300,227);assert(viewingHome);
 sharing.offer("12345678-1234-1234-1234-123456789014",tick);
 assert(sharing.active && !sharing.expire(tick+299999));assert(sharing.expire(tick+300000));
 assert(!sharing.active);
 inbox.older=2;
 tap(260,210);assert(!viewingHome);
 tap(17,120);assert(inbox.requested==1);
 browseMessage();assert(inbox.index==1 && requestedIndex==1 && lastPaint=="history");
 assert(currentEtag=="message1" && inbox.latestOpen && !inbox.busy);
 tap(303,120);assert(inbox.requested==0);
 handleGesture(120,120,100,0);assert(inbox.requested==2);
 responseSize+=SlideSize;browseMessage();
 assert(inbox.index==2 && requestedIndex==2 && slideCount==2 && inbox.requested==-1);
 handleGesture(120,120,-100,0);assert(slide==1 && inbox.requested==-1);
 tap(18,120);assert(inbox.requested==0);
 browseMessage();assert(inbox.index==0 && revealed && slideCount==1);
 truncated=true;tap(18,120);browseMessage();assert(inbox.index==0 && lastPaint=="history-error");
 truncated=false;
 tap(300,227);assert(viewingHome && inbox.index==0 && revealed);
 sharing.offer("12345678-1234-1234-1234-123456789015",tick);
 revealed=false;lightUnread=true;pendingOpened="";pendingHeart="";
 assert(applyRemote(260,210,0,0) && !viewingHome);
 assert(applyRemote(16,120,0,0));browseMessage();
 assert(inbox.index==1 && revealed && lightUnread && pendingOpened.isEmpty());
 assert(applyRemote(299,120,0,0));browseMessage();
 assert(inbox.index==0 && !revealed && lightUnread);
 assert(applyRemote(160,120,0,0) && remotePreview && revealed);
 assert(pendingOpened.isEmpty() && lightUnread);
 assert(!applyRemote(289,25,0,0) && pendingHeart.isEmpty());
 assert(!applyRemote(25,25,0,0) && !drawing);
 assert(applyRemote(300,224,0,0) && viewingHome && !revealed && lightUnread);
 assert(!applyRemote(296,20,0,0) && !showingNetwork);
 touchDown=true;assert(!applyRemote(270,219,0,0));touchDown=false;
 sharing.stop();assert(!applyRemote(170,210,0,0));
 tap(260,210);tap(160,120);assert(revealed && pendingOpened==currentEtag);
 tap(300,227);
 tap(160,215);assert(viewingGallery);
 handleGesture(160,100,-60,0);assert(galleryIndex==1);
 tap(284,20);assert(galleryFavs==2);
 tap(300,225);tap(266,213);tap(15,14);assert(drawing);
 at(1,22,0);lightMode="green";updateTrafficLight();assert(!pins[22]&&!pins[23]&&!pins[27]);
}
