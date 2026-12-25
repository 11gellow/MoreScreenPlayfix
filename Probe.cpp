#define FIX_TEST
#include "Fix.cpp"
// Separate read-only process. Keep the baseline handles fixed for this short trial.
int main(int argc,char** argv){
    int seconds=argc==2?atoi(argv[1]):900;
    if(seconds<1||seconds>900)return 1;
    using DpiAware=BOOL(WINAPI*)(HANDLE);
    auto dpi=(DpiAware)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext");
    if(!dpi||!dpi((HANDLE)-4))return 2;
    CreateDirectoryA("logs",nullptr);
    if(!timing::start("logs/probe-"+stamp()+".csv"))return 3;
    Windows baseline;
    EnumWindows(collectNormal,(LPARAM)&baseline);
    for(auto& e:baseline){
        auto b=e.second.box;
        timing::mark("base",e.first,b.x,b.y,b.w,b.h);
    }
    auto finish=timing::us()+seconds*1000000LL;
    auto burst=timing::us(),flushAt=burst;
    Metrics prev{};
    HWND fg=nullptr;
    while(timing::us()<finish){
        auto now=timing::us();
        auto front=GetForegroundWindow();
        auto screen=metrics();
        if(front!=fg){
            timing::mark("foreground",front);
            fg=front;burst=now+3000000;
        }
        if(prev!=screen){
            timing::mark("metrics",nullptr,0,0,get<0>(screen),get<1>(screen));
            prev=screen;burst=now+3000000;
        }
        if(now<burst){
            timing::mark("sample");
            for(auto& e:baseline){
                DWORD pid=0;RECT r{};
                if(GetWindowThreadProcessId(e.first,&pid)!=e.second.tid||pid!=e.second.pid||
                   IsIconic(e.first)||!GetWindowRect(e.first,&r))continue;
                Box b{r.left,r.top,r.right-r.left,r.bottom-r.top};
                if(!(b==e.second.box)){
                    e.second.box=b;
                    timing::mark("bounds",e.first,b.x,b.y,b.w,b.h);
                }
            }
            timing::mark("sample-end");
        }
        if(now>=flushAt){timing::flush();flushAt=now+200000;}
        Sleep(now<burst?10:25);
    }
    timing::flush();if(timing::output)fclose(timing::output);
}
