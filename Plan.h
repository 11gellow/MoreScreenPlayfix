#pragma once
#include <map>
#include <string>
#include <tuple>
namespace fix {
struct Box {
    int x,y,w,h;
    bool operator==(const Box& b) const {
        return std::tie(x,y,w,h)==std::tie(b.x,b.y,b.w,b.h);
    }
};
struct Display {
    Box area;
    unsigned dpi;
    bool primary;
    bool operator==(const Display& d) const {
        return area==d.area && dpi==d.dpi && primary==d.primary;
    }
};
using Layout=std::map<std::string,Display>;
inline bool contains(Box s, Box r){
    return r.w>0 && r.h>0 && r.x>=s.x && r.y>=s.y &&
           r.x+r.w<=s.x+s.w && r.y+r.h<=s.y+s.h;
}
inline bool compatible(const Layout& old, const Layout& next){
    if(old.empty() || old.size()!=next.size())return false;
    for(auto& p:old){
        auto n=next.find(p.first);
        if(n==next.end() || p.second.primary!=n->second.primary)return false;
    }
    return true;
}
// Tolerate tiny frame overhangs on scaled displays without snapping the
// window to a different size or accepting a substantially straddling window.
inline bool onSecondary(const Display& d,Box r){
    if(d.primary||!d.dpi)return false;
    const Box a=d.area;
    const int pad=std::min(4,int((2*d.dpi+95)/96));
    return contains({a.x-pad,a.y-pad,a.w+2*pad,a.h+2*pad},r)
        && contains(a,{r.x+r.w/2,r.y+r.h/2,1,1});
}
// An empty anchor stays empty across automatic changes. A window displaced
// from the primary must not become a secondary candidate on the return trip.
inline std::string anchor(const Layout& layout,Box r){
    for(auto& p:layout){
        const auto& d=p.second;
        if(onSecondary(d,r))return p.first;
    }
    return {};
}
enum Decision { Skip, AlreadyThere, Move, Changed };
inline Decision plan(const Layout& old,const Layout& next,const std::string& id,
                     Box before,Box actual,Box& target){
    if(id.empty() || !compatible(old,next) || !old.count(id))return Skip;
    auto a=old.at(id), b=next.at(id);
    if(!onSecondary(a,before) || a.dpi!=b.dpi || a.area.w!=b.area.w ||
       a.area.h!=b.area.h || a.area==b.area)return Skip;
    target={before.x+b.area.x-a.area.x,before.y+b.area.y-a.area.y,before.w,before.h};
    if(actual==target)return AlreadyThere;
    return actual==before ? Move : Changed;
}
}

namespace fix {
// Shrinking display: only protect regular windows originating on the primary.
// Covering the new display may indicate the game itself; caller also checks foreground.
inline bool intersects(Box a,Box b){
    return a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h;
}
inline bool primaryTarget(const Layout& from,const Layout& to,Box r,bool resize,Box& dest){
    if(!compatible(from,to))return false;
    for(const auto& item:from){
        const auto& d=item.second;
        if(!d.primary)continue;
        auto a=d.area,b=to.at(item.first).area;
        if(!d.dpi||d.dpi!=to.at(item.first).dpi||a.x!=b.x||a.y!=b.y||
           b.w>a.w||b.h>a.h||a==b||contains(b,r)||r==a||r==b)return false;
        // Permit small invisible borders at the edges, but not straddling windows.
        if(!contains({a.x-16,a.y-16,a.w+32,a.h+32},r))return false;
        bool spill=false;
        for(auto& screen:to)if(!screen.second.primary && intersects(r,screen.second.area))spill=true;
        if(!spill||(!resize&&(r.w>b.w||r.h>b.h)))return false;
        dest=r;
        dest.w=std::min(r.w,b.w);dest.h=std::min(r.h,b.h);
        dest.x=std::max(b.x,std::min(r.x,b.x+b.w-dest.w));
        dest.y=std::max(b.y,std::min(r.y,b.y+b.h-dest.h));
        return !(dest==r);
    }
    return false;
}
}
namespace fix {
// Keep the maximized style. Preserve the original frame/taskbar offsets.
inline bool maxTarget(const Layout& from,const Layout& to,Box old,Box actual,Box& dest){
    if(!compatible(from,to)||!(old==actual))return false;
    for(const auto& item:from){
        const auto& d=item.second;
        if(!d.primary)continue;
        auto a=d.area,b=to.at(item.first).area;
        if(!d.dpi||d.dpi!=to.at(item.first).dpi||a.x!=b.x||a.y!=b.y||
           b.w>a.w||b.h>a.h||a==b)return false;
        int pad=int(d.dpi/6);
        if(!contains({a.x-pad,a.y-pad,a.w+2*pad,a.h+2*pad},old)||
           old.w<a.w*3/4||old.h<a.h*3/4)return false;
        dest={old.x,old.y,old.w+b.w-a.w,old.h+b.h-a.h};
        if(dest.w<=0||dest.h<=0)return false;
        Box inner{old.x+pad,old.y+pad,old.w-2*pad,old.h-2*pad};
        for(const auto& screen:to)
            if(!screen.second.primary&&intersects(inner,screen.second.area))return true;
    }
    return false;
}
}
