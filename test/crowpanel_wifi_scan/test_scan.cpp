#include "../../src/boards/crowpanel/wifi_scan.h"
#include <cassert>
#include <cstdio>
int main(){
 crowwifi::Networks n;
 n.add("",-1,true);assert(n.count==0);
 n.add("home",-80,false);n.add("work",-40,false);n.add("home",-25,true);
 assert(n.count==2&&!std::strcmp(n.data[0].ssid,"home")&&n.data[0].open);
 n.add("home",-99,false);assert(n.count==2&&n.data[0].open);
 for(int i=0;i<30;i++){char ssid[32];std::snprintf(ssid,sizeof ssid,"Network %d",i);n.add(ssid,-60-i,false);}
 assert(n.count==12&&n.pages()==3);
 for(int i=1;i<n.count;i++)assert(n.data[i-1].rssi>=n.data[i].rssi);
 assert(n.hit(0,10,52)==0&&n.hit(1,10,52)==4&&n.hit(2,10,52)==8);
 assert(n.hit(3,10,52)==-1&&n.hit(0,10,88)==-1&&n.hit(0,10,201)==-1);
 n.clear();assert(n.hit(0,10,52)==-1&&n.pages()==1);
 n.add("123456789012345678901234567890123",-20,false);assert(n.count==0);
 n.add("12345678901234567890123456789012",-30,false);assert(n.count==1);
}
