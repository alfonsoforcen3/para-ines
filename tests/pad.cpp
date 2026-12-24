#include "StrokeUndo.h"
#include <cassert>
#include <algorithm>
#include <vector>
#include <cstdlib>
using namespace std;
namespace lgfx {using rgb565_t=uint16_t;}
constexpr int Width=320, Height=240, PadHeight=192;
uint8_t ink[8+Width*PadHeight/8];
StrokeUndo strokeUndo;
bool drawing=false,queued=false,hasInk=false,touchDown=false,remotePreview=false,asleep=false,viewingGallery=false;
int startX,startY,lastX,lastY;
uint32_t nextPoll,viewGeneration,lastInteraction,nextCapture;
struct { bool isEmpty(){return false;} } currentEtag;
struct { bool active=false; void stop(){} } sharing;
void restoreLatest(){}
void paintSlide(const char*){}
void landingScreen(const char*,bool){}
void handleGesture(int,int,int,int){}
uint32_t millis(){return 123;}
struct { int heap=150000; int getFreeHeap(){return heap;} } ESP;
struct {
  uint16_t x,y,pixels[Height][Width];
  bool down=false;
  bool getTouch(uint16_t *a,uint16_t *b){*a=x;*b=y;return down;}
  void fillRect(int a,int b,int w,int h,uint16_t c){
    for(int j=max(0,b);j<min(Height,b+h);j++)
      fill(pixels[j]+max(0,a),pixels[j]+min(Width,a+w),c);
  }
  void fillScreen(uint16_t c){fillRect(0,0,Width,Height,c);}
  void startWrite(){}
  void endWrite(){}
  void pushImage(int a,int b,int w,int h,uint16_t *row){
    assert(h==1 && b<PadHeight);
    copy(row,row+w,pixels[b]+a);
  }
} display;
void padButton(int,int,int,const char*){}
void esp_fill_random(void *p,size_t n){memset(p,42,n);}
const char *ReplyFile="/reply";
vector<uint8_t> saved;
struct File {
  operator bool(){return true;}
  size_t write(uint8_t *p,size_t n){saved.assign(p,p+n);return n;}
  void close(){}
};
struct {
  bool success=true;
  File open(const char*,const char*){return {};}
  bool rename(const char*,const char*){return success;}
} LittleFS;
// INSERT PAD
void pen(int x,int y){display.x=x;display.y=y;display.down=true;readTouch();}
void lift(){display.down=false;readTouch();}
void tap(int x,int y){pen(x,y);lift();}
void undo(){tap(120,215);}
vector<uint8_t> bitmap(){return {ink+8,ink+sizeof(ink)};}
void check(const vector<uint8_t>& expected){
  assert(bitmap()==expected);
  for(int y=0;y<PadHeight;++y) for(int x=0;x<Width;++x)
    assert(display.pixels[y][x]==((expected[y*40+x/8]&(128>>(x%8)))?0x2104:0xffff));
}
int main(){
  openPad();
  auto blank=bitmap();
  undo();tap(278,215);assert(drawing&&!queued&&!hasInk);
  pen(0,90);pen(80,90);pen(319,90);lift();
  auto first=bitmap();assert(hasInk && first!=blank);
  pen(100,0);pen(100,90);pen(100,191);pen(278,215);lift();
  assert(drawing && bitmap()!=first);
  undo();check(first);
  tap(200,215);assert(!hasInk);check(blank);
  undo();check(first);
  tap(319,191);undo();check(first);
  undo();check(blank);assert(!hasInk);
  tap(278,215);assert(!queued && drawing);
  tap(10,10);auto dot=bitmap();
  for(int i=1;i<=4;i++)tap(10+i*10,10);
  for(int i=0;i<5;i++)undo();
  check(dot);
  tap(40,215);assert(!drawing);
  ESP.heap=50000;openPad();undo();check(blank);
  tap(10,10);tap(50,50);
  LittleFS.success=false;tap(278,215);assert(drawing&&!queued);
  undo();undo();check(dot);
  LittleFS.success=true;tap(278,215);
  assert(queued&&!drawing&&saved.size()==sizeof(ink));
  assert(equal(dot.begin(),dot.end(),saved.begin()+8));
}
