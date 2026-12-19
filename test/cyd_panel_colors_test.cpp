#include "../src/boards/cyd/cyd_panel_colors.h"
#include <cassert>
#include <string>
#include <map>
#include <vector>
struct Prefs {
  std::map<std::string,bool> data;
  bool getBool(const char* k,bool d) { return data.count(k)?data[k]:d; }
  void putBool(const char* k,bool v) { data[k]=v; }
};
struct Panel {
  int rot=-1, cmd=-1, data=-1;
  bool invert=false;
  void setRotation(int r) {rot=r; cmd=-1; data=-1;}
  void writecommand(int v){cmd=v;}
  void writedata(int v){data=v;}
  void invertDisplay(bool v){invert=v;}
};
int main(){
  Prefs p; Panel lcd; cydpanel::Colors c;
  c.load(p); c.apply(lcd,1);
  assert(lcd.rot==1 && lcd.cmd==-1 && lcd.invert);
  c.invert=false; c.rgb=true; c.save(p);
  cydpanel::Colors reboot; reboot.load(p);
  const int expected[]={0x40,0x20,0x80,0xe0,0xc0,0x60,0x00,0xa0};
  for(int rot=0;rot<8;rot++){
    reboot.apply(lcd,rot);
    assert(lcd.rot==rot && lcd.cmd==0x36 && lcd.data==expected[rot] && !lcd.invert);
  }
  reboot.defaults(); reboot.save(p); c.load(p); c.apply(lcd,7);
  assert(lcd.rot==7 && lcd.cmd==-1 && lcd.invert && !c.rgb);
}
