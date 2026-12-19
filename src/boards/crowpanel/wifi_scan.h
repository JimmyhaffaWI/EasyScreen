#pragma once
#include <cstring>
#include <cstdint>

// Keep the strongest unique, non-hidden SSIDs without retaining driver buffers.
namespace crowwifi {
constexpr int scanCapacity=12, scanPageSize=4;
constexpr int scanRowTop=52, scanRowStep=37, scanRowHeight=36;
struct Network { char ssid[33]; int32_t rssi; bool open; };
struct Networks {
 Network data[scanCapacity]{};
 int count=0;
 void clear(){count=0;}
 void add(const char* ssid,int32_t rssi,bool open){
  const std::size_t len=std::strlen(ssid);
  if(!len||len>32)return;
  int index=-1;
  for(int i=0;i<count;i++)if(!std::strcmp(ssid,data[i].ssid)){index=i;break;}
  if(index>=0){
   if(data[index].rssi>=rssi)return;
   for(int i=index;i+1<count;i++)data[i]=data[i+1];
   --count;
  }
  int pos=0;while(pos<count&&data[pos].rssi>=rssi)++pos;
  if(pos>=scanCapacity)return;
  if(count<scanCapacity)++count;
  for(int i=count-1;i>pos;i--)data[i]=data[i-1];
  std::memcpy(data[pos].ssid,ssid,len+1);
  data[pos].rssi=rssi;data[pos].open=open;
 }
 int pages()const{return count?(count+scanPageSize-1)/scanPageSize:1;}
 int hit(int page,int x,int y)const{
  if(page<0||page>=pages()||x<8||x>=312||y<scanRowTop)return -1;
  const int row=(y-scanRowTop)/scanRowStep;
  const int i=page*scanPageSize+row;
  return row<scanPageSize&&i<count&&(y-scanRowTop)%scanRowStep<scanRowHeight?i:-1;
 }
};
}
