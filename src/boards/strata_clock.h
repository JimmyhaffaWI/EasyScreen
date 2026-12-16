// Strata owns presentation of local time. System time remains UTC for TLS.
#pragma once
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <sys/time.h>
namespace strata {
struct Zone { const char* name; const char* rule; };
static const Zone zones[]={
 {"UTC","UTC0"},{"US Eastern","EST5EDT,M3.2.0,M11.1.0"},{"US Central","CST6CDT,M3.2.0,M11.1.0"},
 {"US Mountain","MST7MDT,M3.2.0,M11.1.0"},{"US Pacific","PST8PDT,M3.2.0,M11.1.0"},
 {"Arizona","MST7"},{"Alaska","AKST9AKDT,M3.2.0,M11.1.0"},{"Hawaii","HST10"},
 {"UK / Ireland","GMT0BST,M3.5.0/1,M10.5.0/2"},{"Central Europe","CET-1CEST,M3.5.0,M10.5.0/3"},
 {"Eastern Europe","EET-2EEST,M3.5.0/3,M10.5.0/4"},{"India","IST-5:30"},
 {"Japan","JST-9"},{"Australia East","AEST-10AEDT,M10.1.0,M4.1.0/3"},{"Australia West","AWST-8"}
};
enum { ZONE_COUNT=sizeof zones/sizeof zones[0] };
inline int zone(int n){return n>=0&&n<ZONE_COUNT?n:0;}
inline void applyZone(int n){
 const char* rule=zones[zone(n)].rule;const char* current=getenv("TZ");
 if(!current||strcmp(current,rule)){setenv("TZ",rule,1);tzset();}
}
inline bool localDate(time_t now,int z,struct tm& t){
 if(now<1700000000)return false;
 applyZone(z);return localtime_r(&now,&t)!=nullptr;
}
// Numeric local date/time YYYYMMDDHHMM in 24-hour time. Reject normalized dates
// (including nonexistent times during the spring DST transition), not just bad digits.
inline bool parseLocal(const char* s,int z,time_t& out){
 if(!s||strlen(s)!=12)return false;
 for(int i=0;i<12;i++)if(s[i]<'0'||s[i]>'9')return false;
 auto num=[&](int i,int n){int v=0;while(n--)v=v*10+s[i++]-'0';return v;};
 int y=num(0,4),m=num(4,2),d=num(6,2),h=num(8,2),min=num(10,2);
 if(y<2023||y>2037||m<1||m>12||d<1||d>31||h>23||min>59)return false;
 applyZone(z);struct tm t={};t.tm_year=y-1900;t.tm_mon=m-1;t.tm_mday=d;t.tm_hour=h;t.tm_min=min;t.tm_isdst=-1;
 time_t v=mktime(&t);struct tm check={};
 if(v<1700000000||!localtime_r(&v,&check)||check.tm_year!=y-1900||check.tm_mon!=m-1||check.tm_mday!=d||check.tm_hour!=h||check.tm_min!=min)return false;
 out=v;return true;
}
inline bool setLocalClock(const char* s,int z){
 time_t now;if(!parseLocal(s,z,now))return false;
#ifdef ESP_PLATFORM
 struct timeval tv={now,0};return settimeofday(&tv,nullptr)==0;
#else
 // The host simulator must never change the host machine's clock.
 return true;
#endif
}
}
