#include <cassert>
#include <string>
#include "../../src/boards/crowpanel/update_prompt.h"

struct Fake {
 std::string all;
 void rect(int,int,int,int,unsigned){}
 void textBg(int,int,int,int,const char* s,unsigned,int,unsigned){all+=s;all+='|';}
};

int main(){
 using crowupdate::Action;
 using crowupdate::hit;
 assert(hit('?',false,80,190)==Action::Later);
 assert(hit('?',false,240,190)==Action::Now);
 assert(hit('?',false,160,100)==Action::None);
 assert(hit('?',true,240,190)==Action::None);   // already answered: no second NOW
 assert(hit('R',false,240,190)==Action::None);
 assert(hit('D',false,160,190)==Action::Close);
 assert(hit('E',false,160,190)==Action::Close);
 Fake offer;crowupdate::draw(offer,'?',"Pi program",false);
 assert(offer.all.find("NOW|")!=std::string::npos&&offer.all.find("LATER|")!=std::string::npos);
 Fake run;crowupdate::draw(run,'R',"Spotter...",false);
 assert(run.all.find("NOW|")==std::string::npos);
 return 0;
}
