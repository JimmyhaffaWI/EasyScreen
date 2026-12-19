#pragma once
#include <Wire.h>
#include <Preferences.h>
#include <sys/time.h>
#include <ctime>
#include "rtc_calendar.h"

// No separate bus initialization: GT911 touch already owns Wire on GPIO15/16.
// Calls occur on the UI task, or the OTA task while the UI task is paused.
namespace crowrtc {
enum class Status { Unavailable, NeedsSet, Ready, SaveFailed };
inline const char* label(Status s){
 switch(s){case Status::Ready:return "Valid";case Status::NeedsSet:return "Set clock";
  case Status::SaveFailed:return "Save failed";default:return "Unavailable";}
}
inline bool read(uint8_t (&reg)[9]){
 Wire.beginTransmission(address);Wire.write(uint8_t(0));
 if(Wire.endTransmission(false)!=0)return false;
 if(Wire.requestFrom(int(address),int(sizeof reg))!=sizeof reg)return false;
 for(auto& b:reg)b=uint8_t(Wire.read());
 return true;
}
inline bool write(uint8_t reg,const uint8_t* bytes,size_t n){
 Wire.beginTransmission(address);Wire.write(reg);
 const size_t written=Wire.write(bytes,n);
 const bool ok=Wire.endTransmission()==0;
 return written==n&&ok;
}
// The factory firmware may have stored LOCAL time. Only trust calendar data
// after EasyScreen records that it successfully wrote UTC.
inline Status restore(Preferences& prefs){
 uint8_t reg[9]={};int64_t epoch=0;
 if(!read(reg))return Status::Unavailable;
 if(!prefs.getBool("rtcUtc",false)||decode(reg,epoch)!=Result::Valid)return Status::NeedsSet;
 if(int64_t(time(nullptr))<firstEpoch){
  struct timeval tv={time_t(epoch),0};
  if(settimeofday(&tv,nullptr)!=0)return Status::NeedsSet;
 }
 return Status::Ready;
}
inline Status save(Preferences& prefs,int64_t epoch){
 uint8_t reg[9]={},data[7]={};int64_t confirmed=0;
 // Invalidate a previously owned clock before touching its registers.
 if(prefs.getBool("rtcUtc",false)){
  prefs.putBool("rtcUtc",false);
  if(prefs.getBool("rtcUtc",true))return Status::SaveFailed;
 }
 if(!read(reg))return Status::Unavailable;
 if(!encode(epoch,data))return Status::SaveFailed;
 const uint8_t run=0;
 // One burst updates the calendar; reset control1 to normal running mode.
 if(!write(2,data,sizeof data)||!write(0,&run,1)||!read(reg)||
    decode(reg,confirmed)!=Result::Valid||confirmed<epoch||confirmed>epoch+2)
  return Status::SaveFailed;
 prefs.putBool("rtcUtc",true);
 return prefs.getBool("rtcUtc",false)?Status::Ready:Status::SaveFailed;
}
}
