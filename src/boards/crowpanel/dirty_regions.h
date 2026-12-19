#pragma once
namespace crowrender {
struct Area {int x1,y1,x2,y2;};
class DirtyRegions {
 Area dirty_[16]{};
 unsigned count_=0;
public:
 void mark(int x,int y,int w,int h){
  int x1=x<0?0:x,y1=y<0?0:y,x2=x+w-1,y2=y+h-1;
  if(x2>479)x2=479;if(y2>319)y2=319;
  if(x1>x2||y1>y2)return;
  Area area={(int)x1,(int)y1,(int)x2,(int)y2};
  // Merge intersecting regions, keeping distant updates independent.
  for(unsigned i=0;i<count_;){
   const auto q=dirty_[i];
   if(area.x1>q.x2+1||area.x2+1<q.x1||area.y1>q.y2+1||area.y2+1<q.y1){++i;continue;}
   if(q.x1<area.x1)area.x1=q.x1;if(q.y1<area.y1)area.y1=q.y1;
   if(q.x2>area.x2)area.x2=q.x2;if(q.y2>area.y2)area.y2=q.y2;
   dirty_[i]=dirty_[--count_];i=0;
  }
  if(count_==16){dirty_[0]={0,0,479,319};count_=1;return;}
  dirty_[count_++]=area;
 }
 void clear(){count_=0;}
 unsigned size() const{return count_;}
 const Area& at(unsigned i) const{return dirty_[i];}
};
}
