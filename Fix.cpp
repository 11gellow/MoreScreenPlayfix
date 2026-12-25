#include "Desktop.h"
#include "Plan.h"
#include "Timing.h"
#include "Dispatch.h"
using namespace fix;
namespace {
[[maybe_unused]] const wchar_t* eventName=L"Local\\MoreScreenPlayfix.Fix.v2";
HANDLE quit;
bool dirty=false;
[[maybe_unused]] LRESULT CALLBACK fixMessages(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_DISPLAYCHANGE)timing::mark("display-message",nullptr,0,0,LOWORD(lp),HIWORD(lp));
    if(msg==WM_DISPLAYCHANGE || msg==WM_SETTINGCHANGE)dirty=true;
    if(msg==WM_CLOSE){SetEvent(quit);return 0;}
    return DefWindowProcW(h,msg,wp,lp);
}
[[maybe_unused]] BOOL WINAPI cancel(DWORD){SetEvent(quit);return TRUE;}
// This cheap check avoids enumerating devices and applications at high frequency.
using Metrics=tuple<int,int,int,int,int,int,int>;
Metrics metrics(){
    return {GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),
            GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),
            GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),
            GetSystemMetrics(SM_CMONITORS)};
}
struct Window {
    DWORD pid,tid;
    Box box;
    string screen;
    bool zoom=false;
};
using Windows=map<HWND,Window>;
bool readWindow(HWND h,Window& w){
    w.tid=GetWindowThreadProcessId(h,&w.pid);
    if(!w.tid||!w.pid||w.pid==GetCurrentProcessId()||!IsWindowVisible(h)||
       IsIconic(h)||GetWindow(h,GW_OWNER)||h==GetShellWindow()||
       h==GetDesktopWindow()||!IsWindowEnabled(h))return false;
    auto style=GetWindowLongPtrW(h,GWL_STYLE),ex=GetWindowLongPtrW(h,GWL_EXSTYLE);
    if((style&WS_CHILD)||!(style&(WS_CAPTION|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX))||
       (ex&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST|WS_EX_TRANSPARENT)))return false;
    DWORD hidden=0;
    if(FAILED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&hidden,sizeof(hidden)))||hidden)return false;
    RECT r{};
    if(!GetWindowRect(h,&r)||IsRectEmpty(&r))return false;
    w.zoom=IsZoomed(h)!=FALSE;
    w.box={r.left,r.top,r.right-r.left,r.bottom-r.top};
    return true;
}
BOOL CALLBACK collectNormal(HWND h,LPARAM ptr){
    Window w{};
    if(readWindow(h,w))reinterpret_cast<Windows*>(ptr)->emplace(h,w);
    return TRUE;
}
[[maybe_unused]] Layout readLayout(){
    vector<Screen> screens;
    EnumDisplayMonitors(nullptr,nullptr,collect,(LPARAM)&screens);
    Layout l;
    for(auto& s:screens){
        auto r=s.info.rcMonitor;
        if(s.id.find("fallback-")==0||l.count(s.id))return {};
        l[s.id]={{r.left,r.top,r.right-r.left,r.bottom-r.top},s.dpi,bool(s.info.dwFlags&1)};
    }
    return l;
}
bool same(const Window& a,const Window& b){return a.pid==b.pid && a.tid==b.tid && a.zoom==b.zoom;}
bool safeToMove(HWND h,const Window& w){
    GUITHREADINFO gi{};gi.cbSize=sizeof(gi);
    if(!GetGUIThreadInfo(w.tid,&gi) || gi.hwndMoveSize || IsHungAppWindow(h))return false;
    Window check{};
    return readWindow(h,check)&&same(w,check)&&check.box==w.box;
}
bool place(HWND h,Box b,bool size=false){
    return SetWindowPos(h,nullptr,b.x,b.y,b.w,b.h,(size?0:SWP_NOSIZE)|SWP_NOZORDER|SWP_NOACTIVATE|
                        SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS);
}
struct Pending {
    Window from;
    Box target;
    ULONGLONG sent;
    bool restoring;
    // Never resend a move while the application processes the first request.
    const char* verdict(const Window* w,bool transition,ULONGLONG now) const {
        if(!w || !same(*w,from))return "unavailable";
        auto age=now-sent;
        if(w->box==target)return age>=1200?"verified-late":"verified";
        if(transition)return "superseded";
        if(!(w->box==from.box))return "changed";
        if(age>=(restoring?3000u:1200u))return "not-verified";
        return nullptr;
    }
    unsigned interval(ULONGLONG now) const {
        auto age=now-sent;
        return age<250?16:age<1200?50:120;
    }
};
bool expandingPrimary(const Layout& before,const Layout& after){
    if(!compatible(before,after))return false;
    for(const auto& e:before)if(e.second.primary){
        auto a=e.second.area,b=after.at(e.first).area;
        return b.w>=a.w && b.h>=a.h && (b.w>a.w||b.h>a.h);
    }
    return false;
}
enum class Recovery {Drop,Wait,Restore};
struct Saved {
    Window original;
    Box temporary;
    Layout desktop;
    bool applied=false;
    ULONGLONG deadline=0;
    Recovery observe(const Window& w,const Layout& layout,ULONGLONG now){
        if(!same(w,original))return Recovery::Drop;
        bool home=layout==desktop;
        // A late asynchronous shrink may arrive after the desktop has returned.
        if(home && !deadline)deadline=now+5000;
        if(deadline && now>=deadline)return Recovery::Drop;
        if(w.box==temporary){
            applied=true;
            return home?Recovery::Restore:Recovery::Wait;
        }
        // Do not undo a manual move or keep an old request across a fresh entry.
        if(applied || !(w.box==original.box) || (!home && deadline))return Recovery::Drop;
        return Recovery::Wait;
    }
};
struct Engine {
    Layout last;
    Windows known;
    map<HWND,Pending> pending;
    FILE* log;
    bool preview,protect;
    map<HWND,Saved> saved;
    bool console=false;

    void restoreOnStop(){
        for(auto& entry:saved){
            Window w{};auto h=entry.first;auto& s=entry.second;
            if(readWindow(h,w)&&same(w,s.original)&&w.box==s.temporary&&safeToMove(h,w)){
                Box b=s.original.box;
                bool ok=place(h,b,b.w!=w.box.w||b.h!=w.box.h);
                record(ok?"stop-restore-request":"stop-restore-failed",h,w,b);
            }
        }
    }
    void record(const char* action,HWND h,const Window& w,Box b,DWORD err=0,string when={}){
        if(when.empty())when=stamp();
        fprintf(log,"%s,%s,%llu,%lu,%s,%d,%d,%d,%d,%lu,%d,%d,%d,%d,%d\n",when.c_str(),action,
            (unsigned long long)(UINT_PTR)h,w.pid,appName(w.pid).c_str(),w.box.x,w.box.y,b.x,b.y,err,w.box.w,w.box.h,b.w,b.h,int(w.zoom));
        if(!console)return;
        printf("%s HWND=%llu (%d,%d) -> (%d,%d)\n",action,(unsigned long long)(UINT_PTR)h,w.box.x,w.box.y,b.x,b.y);
    }
    void scan(const Layout& next){
        auto scanStart=GetTickCount64();
        timing::mark("scan-start");
        Windows current;
        bool transition=!(last==next);
        bool reset=!compatible(last,next);
        if(!reset && (transition || !pending.empty())){
            // Only pre-existing eligible windows can be moved. Refresh the rest
            // on the next normal scan, not in the display switch critical path.
            for(const auto& entry:known){
                if(transition && !protect && entry.second.screen.empty()) {
                    current.emplace(entry);
                    continue;
                }
                Window w{};
                timing::mark("read-start",entry.first);
                if(readWindow(entry.first,w))current.emplace(entry.first,w);
                timing::mark("read-end",entry.first,w.box.x,w.box.y,w.box.w,w.box.h);
            }
        }else if(!EnumWindows(collectNormal,(LPARAM)&current))return;
        timing::mark("scan-end");
        // A slow enumeration may have straddled the display switch.
        if(GetTickCount64()-scanStart>30 && !(readLayout()==next))return;
        if(transition){
            if(console)for(const auto& item:next){
                auto b=item.second.area;
                printf("%s %s origin=(%d,%d) %dx%d\n",item.first.c_str(),item.second.primary?"primary":"secondary",b.x,b.y,b.w,b.h);
            }
            fprintf(log,"%s,%s,0,0,,0,0,0,0,0,,,,,\n",stamp().c_str(),reset?"baseline":"layout");
        }
        for(auto it=pending.begin();it!=pending.end();){
            auto w=current.find(it->first);
            auto& p=it->second;
            auto actual=w==current.end()?nullptr:&w->second;
            auto status=p.verdict(actual,transition,GetTickCount64());
            if(!status){
                *actual=p.from;
                ++it;continue;
            }
            timing::mark(status,it->first);
            record(status,it->first,p.from,actual&&same(*actual,p.from)?actual->box:p.target);
            it=pending.erase(it);
        }
        vector<pair<HWND,Box>> jobs,primaryJobs;
        for(auto it=saved.begin();it!=saved.end();){
            auto h=it->first;
            auto w=current.find(h);
            auto& s=it->second;
            bool wasApplied=s.applied;
            auto state=reset||w==current.end()?Recovery::Drop:
                s.observe(w->second,next,GetTickCount64());
            if(state==Recovery::Drop){
                it=saved.erase(it);
                continue;
            }
            if(!wasApplied && s.applied && !transition)
                timing::mark("temporary-observed",h);
            if(state==Recovery::Restore && !pending.count(h))
                primaryJobs.emplace_back(h,s.original.box);
            ++it;
        }
        for(auto& entry:current){
            HWND h=entry.first;auto& w=entry.second;
            if(saved.count(h)){
                w.screen.clear();
                continue;
            }
            if(pending.count(h))continue;
            auto prev=known.find(h);
            if(reset||prev==known.end()||!same(prev->second,w)){
                w.screen=anchor(next,w.box);continue;
            }
            const Window& old=prev->second;
            w.screen=old.screen;
            if(!transition){
                if(!(old.box==w.box))w.screen=anchor(next,w.box);
                continue;
            }
            // A fullscreen player can be both maximized and exactly monitor-sized.
            // Follow its original secondary before considering primary protection.
            if(w.zoom && old.screen.empty()){
                if(!protect)continue;
                Box dest{};
                // safeToMove rechecks zoom, identity and bounds just before dispatch.
                if(h!=GetForegroundWindow() && maxTarget(last,next,old.box,w.box,dest))
                    primaryJobs.emplace_back(h,dest);
                continue;
            }
            Box target{};
            if(protect && old.screen.empty()){
                if(old.box==w.box && h!=GetForegroundWindow() &&
                         primaryTarget(last,next,w.box,GetWindowLongPtrW(h,GWL_STYLE)&WS_THICKFRAME,target)){
                    primaryJobs.emplace_back(h,target);
                }
                continue;
            }
            auto decision=plan(last,next,old.screen,old.box,w.box,target);
            if(decision==AlreadyThere){record("already",h,old,target);continue;}
            if(decision==Changed){record("changed",h,old,w.box);w.screen.clear();continue;}
            if(decision!=Move){
                if(!old.screen.empty() && anchor(next,w.box)!=old.screen)w.screen.clear();
                continue;
            }
            if(preview){record("preview",h,w,target);continue;}
            jobs.emplace_back(h,target);
        }

        for(auto job:primaryJobs){
            if(preview) record("primary-preview",job.first,current.at(job.first),job.second);
            else jobs.push_back(job);
        }
        // Recheck all identities and positions once immediately before submission.
        if(!jobs.empty()){
            timing::mark("recheck-start");
            if(!(readLayout()==next)){timing::mark("discard");return;}
            timing::mark("recheck-end");
        }
        if(!jobs.empty()){
            struct Result {
                long long guard=0,submit=0,returned=0;
                ULONGLONG sent=0;
                bool primary=false,restoring=false,ok=false;
                DWORD error=0;
                string when;
            };
            vector<Result> results(jobs.size());
            vector<DWORD> pids;
            const Windows& snapshot=current;
            for(size_t i=0;i<jobs.size();++i){
                auto h=jobs[i].first;
                const auto& w=snapshot.at(h);
                pids.push_back(w.pid);
                results[i].primary=protect&&w.screen.empty();
                results[i].restoring=results[i].primary&&saved.count(h);
            }
            const auto startMetrics=metrics();
            // Workers only read the snapshot and write their own fixed result slot.
            auto submitOne=[&](size_t i){
                auto h=jobs[i].first;auto target=jobs[i].second;
                const auto& w=snapshot.at(h);
                auto& r=results[i];
                r.guard=timing::us();
                if(safeToMove(h,w)&&metrics()==startMetrics&&
                   WaitForSingleObject(quit,0)==WAIT_TIMEOUT&&
                   (!r.primary||r.restoring||h!=GetForegroundWindow())){
                    r.submit=timing::us();
                    r.ok=place(h,target,w.box.w!=target.w||w.box.h!=target.h);
                    if(!r.ok)r.error=GetLastError();
                    r.returned=timing::us();
                    r.sent=GetTickCount64();
                }
                r.when=stamp();
            };
            if(expandingPrimary(last,next)){
                timing::mark("parallel");
                dispatchByPid(pids,submitOne);
            }else{
                timing::mark("serial");
                for(size_t i=0;i<jobs.size();++i)submitOne(i);
            }
            // Only the coordinator touches the logs, saved state or verification queue.
            vector<timing::Point> trace;
            for(size_t i=0;i<jobs.size();++i){
                const auto& r=results[i];
                auto h=jobs[i].first;auto target=jobs[i].second;
                const auto& w=snapshot.at(h);
                if(timing::output){
                    trace.push_back({r.guard,"guard",h,0,0,0,0});
                    if(r.submit){
                        trace.push_back({r.submit,"submit",h,target.x,target.y,target.w,target.h});
                        trace.push_back({r.returned,r.ok?"returned":"failed",h,0,0,0,0});
                    }
                }
                const char* status="skipped";
                if(r.ok){
                    if(r.restoring)saved.erase(h);
                    else if(r.primary)saved[h]={w,target,last};
                    pending[h]={w,target,r.sent,r.restoring};
                    status=r.primary?(w.zoom?(r.restoring?"max-restore":"max-protect"):
                        (r.restoring?"restore-request":"protect-request")):"requested";
                }else if(r.submit){
                    status=r.error==ERROR_ACCESS_DENIED?"access-denied":"failed";
                }
                record(status,h,w,target,r.error,r.when);
            }
            stable_sort(trace.begin(),trace.end(),[](const auto& a,const auto& b){return a.at<b.at;});
            timing::points.insert(timing::points.end(),trace.begin(),trace.end());
        }
        last=next;known.swap(current);
    }
};
}
#ifndef FIX_TEST
int main(int argc,char** argv){
    string op=argc==2?argv[1]:"";
    // The GUI-subsystem login build runs without a console or persistent logs.
    bool background=op=="--login";
    if(background)op="--protect";
    if(op=="--stop"){
        HANDLE e=OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName);
        if(!e){
            if(GetLastError()==ERROR_ACCESS_DENIED){puts("Stopping this instance requires elevation.");return 8;}
            puts("Fix is not running.");return 1;
        }
        SetEvent(e);CloseHandle(e);return 0;
    }
    if(op!="--apply"&&op!="--preview"&&op!="--protect"&&op!="--preview-protect"){puts("Fix --apply | --protect | --preview | --preview-protect | --stop");return 2;}
    quit=CreateEventW(nullptr,TRUE,FALSE,eventName);
    if(!quit||GetLastError()==ERROR_ALREADY_EXISTS){puts("Fix already running or unavailable.");return 3;}
    bool elevated=false;
    if(op=="--apply"||op=="--protect"){
        HANDLE token=nullptr;
        TOKEN_ELEVATION elevation{};DWORD size=0;
        if(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)){
            if(GetTokenInformation(token,TokenElevation,&elevation,sizeof(elevation),&size))
                elevated=elevation.TokenIsElevated!=0;
            printf("Mode: %s\n",elevation.TokenIsElevated?"elevated":"standard");
            CloseHandle(token);
        }
    }
    SetConsoleCtrlHandler(cancel,TRUE);
    using DpiAware=BOOL(WINAPI*)(HANDLE);
    auto dpi=(DpiAware)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext");
    if(!dpi||!dpi((HANDLE)-4))return 4;
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=fixMessages;wc.lpszClassName=L"MoreScreenPlayfixV2";
    if(!RegisterClassW(&wc)||!CreateWindowW(wc.lpszClassName,L"",0,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr))return 5;
    if(!background)CreateDirectoryA("logs",nullptr);
    auto run=stamp();
    if(!background&&!timing::start("logs/stages-"+run+".csv"))return 7;
    string path=background?"NUL":"logs/fix-"+run+".csv";
    Engine engine{};engine.preview=op=="--preview"||op=="--preview-protect";engine.protect=op=="--protect"||op=="--preview-protect";engine.log=fopen(path.c_str(),"wb");
    if(!engine.log)return 6;
    engine.console=IsWindowVisible(GetConsoleWindow())!=FALSE || GetFileType(GetStdHandle(STD_OUTPUT_HANDLE))==FILE_TYPE_PIPE;
    fprintf(engine.log,"time,action,hwnd,pid,app,x,y,to_x,to_y,error,w,h,to_w,to_h,maximized\n");
    fprintf(engine.log,"%s,v2.6.3-test-trace-%s-%s,0,0,,0,0,0,0,0,,,,,\n",stamp().c_str(),op.c_str()+2,elevated?"admin":"standard");
    printf("MoreScreenPlayfix v2.6.3-test %s | %s\nReturn to desktop before stopping. Ctrl+C or StopFix.cmd to stop.\n",op.c_str(),path.c_str());
    fflush(stdout);
    auto due=GetTickCount64();auto prevMetrics=metrics();
    while(WaitForSingleObject(quit,0)==WAIT_TIMEOUT){
        MSG msg;
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
        auto now=GetTickCount64();
        auto observed=metrics();
        if(!dirty&&now<due && observed==prevMetrics){
            MsgWaitForMultipleObjects(1,&quit,FALSE,(DWORD)min<ULONGLONG>(32,due-now),QS_ALLINPUT);continue;
        }
        if(observed!=prevMetrics)timing::mark("metrics",nullptr,0,0,get<0>(observed),get<1>(observed));
        timing::mark("layout-start");
        prevMetrics=observed; dirty=false;
        auto l=readLayout();
        if(l.empty()){timing::mark("empty");timing::flush();due=now+100;continue;}
        bool transition=!(l==engine.last);
        timing::mark(transition?"layout-changed":"layout-same");
        if(transition){
            // For pure translations with unchanged device identities the second
            // layout read in scan() replaces a fixed debounce. For hotplug, wait.
            if(!engine.last.empty() && !compatible(engine.last,l)){
                if(WaitForSingleObject(quit,100)==WAIT_OBJECT_0)break;
                if(!(readLayout()==l)){due=now+50;continue;}
            }
            fprintf(engine.log,"%s,detected,0,0,,0,0,0,0,0,,,,,\n",stamp().c_str());
        }
        engine.scan(l);
        timing::mark("cycle-end");
        timing::flush();
        fflush(engine.log);
        if(engine.console)fflush(stdout);
        auto done=GetTickCount64();
        unsigned delay=transition?80:350;
        for(const auto& item:engine.pending)delay=min(delay,item.second.interval(done));
        due=done+delay;
    }
    engine.restoreOnStop();
    fclose(engine.log);
    timing::flush();if(timing::output)fclose(timing::output);
}
#endif

