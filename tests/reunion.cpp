#include <cassert>
#include <ctime>
#include <cstdio>
#include <string>
#include "Reunion.h"

time_t simulated=0,lastCountdownSecond=-1;
#define time(x) simulated
int64_t reunionEpoch=TurkeyAt;
bool hasActiveReunion(){return reunionEpoch>0;}
int reunionPillY(){return 128;}
int icon=0, middle_center=0;
void drawMountain(int,int){icon=1;}
void drawTurkishFlag(int,int){icon=2;}
namespace fonts { int Font2; }
struct {
 std::string text;
 bool getBuffer(){return true;}
 void setColorDepth(int){}
 bool createSprite(int,int){return true;}
 void fillScreen(int){}
 void fillRect(int,int,int,int,int){}
 void setTextColor(int){}
 void setTextDatum(int){}
 void setFont(int*){}
 void drawString(const char* s,int,int){text=s;}
 void pushSprite(int,int){}
} display,countdownSprite;
// INSERT CLOCK
int main(){
 simulated=1798271999; // 2026-12-26 07:59:59 UTC
 drawReunionTime();
 assert(icon==1 && countdownSprite.text=="0m 01s");
 ++simulated;
 drawReunionTime();
 assert(icon==2 && countdownSprite.text=="32d 03h 00m 00s");
 lastCountdownSecond=-1;icon=0;
 ++simulated;drawReunionTime();
 assert(icon==2 && countdownSprite.text=="32d 02h 59m 59s");
 simulated=1801047600;drawReunionTime();
 assert(icon==2 && countdownSprite.text=="Nos vemos hoy!");
 assert(reunionStage(0,MountainAt-1).target==0);
 assert(reunionStage(TurkeyAt+60,MountainAt-1).target==TurkeyAt+60);
}
