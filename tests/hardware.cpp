#include <cassert>
#include <ctime>
#include <cstring>
#include <string>
#include <cstdint>
#include <cstdlib>
struct String:std::string{
 using std::string::string;
 bool isEmpty()const{return empty();}
 bool startsWith(const char*s)const{return find(s)==0;}
};
#include "Sharing.h"
Sharing sharing;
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
void drawGreeting(){} void markLightRead(){lightUnread=false;} void drawGalleryHeart(){}
void drawControls(){} void blankPad(){} String badge;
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
 assert(pixel332(255,0,0)==224 && pixel332(0,255,0)==28 && pixel332(0,0,255)==3);
 tap(160,215);assert(viewingGallery);
 handleGesture(160,100,-60,0);assert(galleryIndex==1);
 tap(284,20);assert(galleryFavs==2);
 tap(300,225);tap(266,213);tap(15,14);assert(drawing);
 at(1,22,0);lightMode="green";updateTrafficLight();assert(!pins[22]&&!pins[23]&&!pins[27]);
}
