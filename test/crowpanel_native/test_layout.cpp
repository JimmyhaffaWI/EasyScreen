#include "../../src/boards/crowpanel/native_layout.h"
#include <cassert>
#include <initializer_list>
using namespace crownative;
static bool contains(const Menu& m, Setting item) {
  for (int i=0;i<m.count;++i) if(m.items[i]==item) return true;
  return false;
}
int main() {
  assert(width == 480 && height == 320);
  Rect controls[] = {previous(), home(), next()};
  for (int i=0;i<menuCapacity;++i) {
    auto a=menuCell(i);
    assert(touchable(a) && !overlaps(a,title()));
    for (int j=i+1;j<menuCapacity;++j) assert(!overlaps(a,menuCell(j)));
    for (auto r:controls) assert(!overlaps(a,r));
  }
  for (int i=0;i<3;++i) {
    assert(touchable(controls[i]));
    for(int j=i+1;j<3;++j) assert(!overlaps(controls[i],controls[j]));
  }
  for (auto look:{Look::Classic,Look::Horizon,Look::Nexus,Look::Uniden}) {
    for(int bits=0;bits<16;++bits) {
      Accessories a{bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8)};
      auto display=menu(look,Section::Display,a);
      assert(contains(display,Setting::Brightness)&&contains(display,Setting::Layout));
      assert(contains(display,Setting::InfoBox)==(look==Look::Classic||look==Look::Nexus));
      assert(contains(display,Setting::HorizonScene)==(look==Look::Horizon));
      assert(contains(display,Setting::Colors)==(look!=Look::Horizon));
      assert(contains(display,Setting::AlertButtons)==(look!=Look::Uniden));
      auto connections=menu(look,Section::Connections,a);
      assert(connections.count==4+int(a.piSupported&&a.piConnected)+int(a.jammerSupported&&a.jammerConnected));
      assert(contains(connections,Setting::Pi)==(a.piSupported&&a.piConnected));
      assert(contains(connections,Setting::Jammer)==(a.jammerSupported&&a.jammerConnected));
      auto system=menu(look,Section::System,a);
      assert(system.count==2 && contains(system,Setting::Diagnostics) && contains(system,Setting::SoftwareUpdate));
      for(auto m:{display,connections,system}) {
        assert(m.count<=menuCapacity);
        for(int i=0;i<menuCapacity;++i) {
          auto r=menuCell(i);
          assert(m.hit(r.x+r.w/2,r.y+r.h/2)==(i<m.count?i:-1));
          assert(m.hit(r.right(),r.y)==-1);
        }
        assert(m.hit(0,0)==-1 && m.hit(home().x,home().y)==-1);
      }
    }
  }
  Rect classicAreas[]={classic::info(),classic::direction(),classic::band(),
    classic::state(),classic::frequency(),classic::units(),classic::signal(),
    classic::status(),classic::mute(),classic::lockout()};
  for(unsigned i=0;i<sizeof classicAreas/sizeof *classicAreas;++i) {
    assert(fits(classicAreas[i]));
    for(unsigned j=i+1;j<sizeof classicAreas/sizeof *classicAreas;++j)
      assert(!overlaps(classicAreas[i],classicAreas[j]));
  }
  assert(touchable(classic::mute())&&touchable(classic::lockout()));
}
