#define FIX_TEST
#include "Fix.cpp"
#include <cassert>
int main(){
    SetProcessDPIAware(); auto m=readLayout();
    Windows normal;EnumWindows(collectNormal,(LPARAM)&normal);
    printf("screens=%zu normal=%zu\n",m.size(),normal.size());
    for(auto& p:normal){
        auto& w=p.second;
        printf("%llu %s %s resizable=%d safe=%d zoom=%d\n",(unsigned long long)(UINT_PTR)p.first,appName(w.pid).c_str(),anchor(m,w.box).c_str(),!!(GetWindowLongPtrW(p.first,GWL_STYLE)&WS_THICKFRAME),safeToMove(p.first,w),w.zoom);
    }
}


