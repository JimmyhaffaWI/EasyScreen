#pragma once
#include <cstring>
#include <cstddef>

// Touch editor for the existing "ssid"/"pass" preferences. No network
// operation or persistent write occurs until the user confirms Save.
namespace crowwifi {
constexpr int cols=9, rows=4, keyLeft=2, keyTop=56, keyW=35, keyH=36;
constexpr int footerTop=202, footerW=64;
constexpr std::size_t ssidMax=32, passMax=64;
enum class Field { None, Network, Password };
enum class Mode { Lower, Upper, Symbols };
enum class Action { None, Cancel, Mode, Clear, Delete, Confirm };
inline const char* keys(Mode mode) {
 switch(mode){
  case Mode::Lower:return "abcdefghijklmnopqrstuvwxyz0123456789";
  case Mode::Upper:return "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  default:return " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
 }
}
inline char keyAt(Mode mode,int x,int y){
 if(x<keyLeft||x>=keyLeft+cols*keyW||y<keyTop||y>=keyTop+rows*keyH)return 0;
 const int i=(y-keyTop)/keyH*cols+(x-keyLeft)/keyW;
 const char* k=keys(mode);
 return i<(int)std::strlen(k)?k[i]:0;
}
inline Action footerAt(int x,int y){
 if(x<0||x>=320||y<footerTop||y>=240)return Action::None;
 return static_cast<Action>(static_cast<int>(Action::Cancel)+x/footerW);
}
struct Editor {
 Field field=Field::None;
 Mode mode=Mode::Lower;
 char ssid[ssidMax+1]={}, pass[passMax+1]={};
 bool changedNetwork=false;
 void reset(){
  std::memset(ssid,0,sizeof ssid);std::memset(pass,0,sizeof pass);
  field=Field::None;mode=Mode::Lower;changedNetwork=false;
 }
 void begin(const char* network,const char* password){
  reset();
  std::strncpy(ssid,network,ssidMax);
  std::strncpy(pass,password,passMax);
  field=Field::Network;
 }
 char* value(){return field==Field::Network?ssid:pass;}
 const char* value()const{return field==Field::Network?ssid:pass;}
 std::size_t limit()const{return field==Field::Network?ssidMax:passMax;}
 void key(char c){
  if(field==Field::None||!c)return;
  const std::size_t n=std::strlen(value());
  if(n>=limit())return;
  value()[n]=c;value()[n+1]=0;
  if(field==Field::Network)changedNetwork=true;
 }
 void clear(){
  if(field==Field::None)return;
  std::memset(value(),0,limit()+1);
  if(field==Field::Network)changedNetwork=true;
 }
 void erase(){
  if(field==Field::None)return;
  const std::size_t n=std::strlen(value());
  if(n){value()[n-1]=0;if(field==Field::Network)changedNetwork=true;}
 }
 void cycle(){mode=mode==Mode::Lower?Mode::Upper:mode==Mode::Upper?Mode::Symbols:Mode::Lower;}
 bool next(){
  if(field!=Field::Network||!ssid[0])return false;
  if(changedNetwork)std::memset(pass,0,sizeof pass);
  field=Field::Password;mode=Mode::Lower;return true;
 }
};
}
