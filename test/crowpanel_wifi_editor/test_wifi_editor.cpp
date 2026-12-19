#include "../../src/boards/crowpanel/wifi_editor.h"
#include <cassert>
#include <string>
using namespace crowwifi;
int main(){
 Editor e;
 e.begin("HomeNet","ExistingPassword");
 assert(e.field==Field::Network&&e.next());
 assert(std::string(e.pass)=="ExistingPassword");
 e.begin("HomeNet","ExistingPassword");e.clear();assert(!e.next());
 for(char c:std::string("NewNet"))e.key(c);
 assert(e.next()&&!e.pass[0]);
 // All printable ASCII characters are available somewhere on the keyboard.
 for(int c=32;c<127;c++){
  bool found=false;
  for(auto m:{Mode::Lower,Mode::Upper,Mode::Symbols})
   for(int r=0;r<rows;r++)for(int k=0;k<cols;k++)
    found|=keyAt(m,keyLeft+k*keyW+keyW/2,keyTop+r*keyH+keyH/2)==c;
  assert(found);
 }
 e.cycle();assert(e.mode==Mode::Upper);e.cycle();assert(e.mode==Mode::Symbols);
 e.cycle();assert(e.mode==Mode::Lower);
 for(int i=0;i<80;i++)e.key('x');
 assert(std::strlen(e.pass)==passMax);e.erase();assert(std::strlen(e.pass)==passMax-1);
 e.clear();assert(!e.pass[0]);
 e.reset();assert(e.field==Field::None&&!e.ssid[0]&&!e.pass[0]);e.key('x');assert(!e.pass[0]);
 e.begin("","");for(int i=0;i<40;i++)e.key('a');assert(std::strlen(e.ssid)==ssidMax);
 assert(footerAt(0,footerTop)==Action::Cancel&&footerAt(319,239)==Action::Confirm);
 assert(footerAt(320,239)==Action::None&&footerAt(100,201)==Action::None);
 assert(!keyAt(Mode::Lower,0,56)&&!keyAt(Mode::Lower,317,56));
 assert(!keyAt(Mode::Lower,20,200));
}
