#pragma once
#include <cstdint>
// BM8563 calendar codec. The external RTC stores UTC, never local wall time.
// Restricted to the existing Strata supported epoch (2023-2037).
namespace crowrtc {
constexpr uint8_t address=0x51;
constexpr int64_t firstEpoch=1700000000LL;
constexpr int64_t endEpoch=2145916800LL; // 2038-01-01 00:00:00 UTC
struct Calendar { int year,month,day,hour,minute,second; };
inline bool leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
inline int monthDays(int y,int m){
 const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
 return m<1||m>12?0:days[m-1]+(m==2&&leap(y)?1:0);
}
inline bool toEpoch(Calendar c,int64_t& epoch){
 if(c.year<2023||c.year>2037||c.month<1||c.month>12||c.day<1||
    c.day>monthDays(c.year,c.month)||c.hour<0||c.hour>23||
    c.minute<0||c.minute>59||c.second<0||c.second>59)return false;
 int64_t days=0;
 for(int y=1970;y<c.year;y++)days+=leap(y)?366:365;
 for(int m=1;m<c.month;m++)days+=monthDays(c.year,m);
 days+=c.day-1;
 const int64_t t=days*86400+c.hour*3600+c.minute*60+c.second;
 if(t<firstEpoch||t>=endEpoch)return false;
 epoch=t;return true;
}
inline bool fromEpoch(int64_t epoch,Calendar& c){
 if(epoch<firstEpoch||epoch>=endEpoch)return false;
 int days=int(epoch/86400),seconds=int(epoch%86400);
 int y=1970,m=1;
 while(days>=(leap(y)?366:365)){days-=leap(y)?366:365;++y;}
 while(days>=monthDays(y,m)){days-=monthDays(y,m);++m;}
 c={y,m,days+1,seconds/3600,(seconds/60)%60,seconds%60};return true;
}
inline int unbcd(uint8_t b){return (b&15)>9||(b>>4)>9?-1:(b>>4)*10+(b&15);}
inline uint8_t bcd(int v){return uint8_t((v/10)*16+v%10);}
// A contiguous register read from address 0 includes control/status and calendar.
enum class Result { Valid, LowVoltage, Stopped, Invalid };
inline Result decode(const uint8_t (&reg)[9],int64_t& epoch){
 if(reg[2]&0x80)return Result::LowVoltage;
 if(reg[0]&0x20)return Result::Stopped;
 if((reg[7]&0x80)||(reg[6]&7)>6)return Result::Invalid;
 Calendar c{2000+unbcd(reg[8]),unbcd(reg[7]&0x1F),unbcd(reg[5]&0x3F),
   unbcd(reg[4]&0x3F),unbcd(reg[3]&0x7F),unbcd(reg[2]&0x7F)};
 return toEpoch(c,epoch)?Result::Valid:Result::Invalid;
}
// Registers 02..08, written consecutively. A fully confirmed write clears VL.
inline bool encode(int64_t epoch,uint8_t (&out)[7]){
 Calendar c{};
 if(!fromEpoch(epoch,c))return false;
 out[0]=bcd(c.second);out[1]=bcd(c.minute);out[2]=bcd(c.hour);
 out[3]=bcd(c.day);out[4]=uint8_t((epoch/86400+4)%7);
 out[5]=bcd(c.month);out[6]=bcd(c.year-2000);return true;
}
}
