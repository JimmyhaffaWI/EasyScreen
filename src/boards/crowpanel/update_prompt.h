// update_prompt.h - the Pi box's "update available" screen (NOW / LATER), then its progress and result. Drawn on the
// 320x240 canvas every LVGL look shares. state: '?' offer, 'R' installing, 'D' done, 'E' failed.
#pragma once

namespace crowupdate {

enum class Action { None, Now, Later, Close };

// G: textBg(x,y,w,h,text,color,size,background) and rect(x,y,w,h,color).
template<class G> void draw(G& g,char state,const char* text,bool starting){
 const unsigned bg=0x000000,white=0xFFFFFF,grey=0x9A9A9A,blue=0x2563EB,dark=0x333333,red=0xFF3B30,green=0x55E080;
 g.rect(0,0,320,240,bg);
 const char* title=state=='?'?"PI UPDATE":state=='R'?"UPDATING PI":state=='D'?"UPDATE DONE":"UPDATE FAILED";
 g.textBg(0,16,320,40,title,state=='E'?red:state=='D'?green:white,1,bg);
 g.textBg(8,70,304,36,state=='?'&&starting?"Starting...":text,white,0,bg);
 if(state=='?'&&!starting){
  g.textBg(8,108,304,28,"Install it now?",grey,0,bg);
  g.textBg(8,160,144,64,"LATER",white,1,dark);
  g.textBg(168,160,144,64,"NOW",white,1,blue);
 }else if(state=='R'||state=='?'){
  g.textBg(8,150,304,28,"Keep the Pi powered",grey,0,bg);
 }else{
  g.textBg(88,160,144,64,"OK",white,1,dark);
 }
}

// x, y on the 320x240 canvas.
inline Action hit(char state,bool starting,int x,int y){
 if(y<160||y>=224)return Action::None;
 if(state=='?'&&!starting){
  if(x>=8&&x<152)return Action::Later;
  if(x>=168&&x<312)return Action::Now;
 }else if((state=='D'||state=='E')&&x>=88&&x<232)return Action::Close;
 return Action::None;
}

}
