#include "../../src/boards/crowpanel/rtc_calendar.h"
#include <cassert>
#include <cstring>
using namespace crowrtc;
int main(){
 int64_t t=0;
 assert(toEpoch({2026,12,19,22,0,0},t)&&t==1797717600LL);
 for(int y=2024;y<=2037;y++)for(int m=1;m<=12;m++)for(int d=1;d<=monthDays(y,m);d++){
  Calendar c{y,m,d,23,59,59},round{};
  assert(toEpoch(c,t));assert(fromEpoch(t,round));
  assert(round.year==y&&round.month==m&&round.day==d&&round.hour==23&&round.minute==59&&round.second==59);
  uint8_t data[7]={},reg[9]={};assert(encode(t,data));std::memcpy(reg+2,data,7);
  int64_t back=0;assert(decode(reg,back)==Result::Valid&&back==t);
  reg[2]|=0x80;assert(decode(reg,back)==Result::LowVoltage);
  reg[2]&=0x7f;reg[0]=0x20;assert(decode(reg,back)==Result::Stopped);
 }
 assert(!toEpoch({2026,2,29,12,0,0},t));
 assert(!toEpoch({2028,4,31,0,0,0},t));
 assert(!toEpoch({2038,1,1,0,0,0},t));
 assert(!toEpoch({2023,1,1,0,0,0},t));
 uint8_t reg[9]={0,0,0,0,0,0x19,0,0x12,0x26};
 assert(decode(reg,t)==Result::Valid);
 reg[3]=0x6A;assert(decode(reg,t)==Result::Invalid);
 reg[3]=0;reg[7]|=0x80;assert(decode(reg,t)==Result::Invalid);
}
