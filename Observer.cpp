#include "Desktop.h"
static const wchar_t* stopName=L"Local\\MoreScreenPlayfix.Observer.v1";
static HANDLE stopEvent;
static bool notified=false;
static LRESULT CALLBACK onMessage(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_DISPLAYCHANGE || msg==WM_SETTINGCHANGE) notified=true;
    if(msg==WM_CLOSE){SetEvent(stopEvent);return 0;}
    return DefWindowProcW(h,msg,w,l);
}
static BOOL WINAPI ctrl(DWORD){SetEvent(stopEvent);return TRUE;}
struct Snapshot {vector<Screen>* screens;map<UINT_PTR,string> rows;};
static BOOL CALLBACK collectWindow(HWND h,LPARAM ptr){
    if(!IsWindowVisible(h)||h==GetShellWindow()||h==GetDesktopWindow())return TRUE;
    DWORD pid=0;GetWindowThreadProcessId(h,&pid);
    if(!pid||pid==GetCurrentProcessId())return TRUE;
    LONG_PTR style=GetWindowLongPtrW(h,GWL_EXSTYLE);
    if((style&WS_EX_TOOLWINDOW)&&!(style&WS_EX_APPWINDOW))return TRUE;
    DWORD cloaked=0;
    if(SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return TRUE;
    RECT r{};
    if(!GetWindowRect(h,&r)||IsRectEmpty(&r))return TRUE;
    auto& snap=*reinterpret_cast<Snapshot*>(ptr);
    bool mini=IsIconic(h);
    ostringstream row;
    row<<(UINT_PTR)h<<','<<pid<<','<<appName(pid)<<','<<(mini?"min":IsZoomed(h)?"max":"normal")<<',';
    if(mini)row<<",,,,,,";
    else{
        auto mon=MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST);
        auto it=find_if(snap.screens->begin(),snap.screens->end(),[&](const Screen& s){return s.h==mon;});
        if(it==snap.screens->end())return TRUE;
        auto origin=it->info.rcMonitor;
        row<<it->id<<','<<rect(r)<<','<<r.left-origin.left<<','<<r.top-origin.top;
    }
    snap.rows[(UINT_PTR)h]=row.str();
    return TRUE;
}
int main(int argc,char**argv){
    if(argc==2 && string(argv[1])=="--stop"){
        HANDLE e=OpenEventW(EVENT_MODIFY_STATE,FALSE,stopName);
        if(!e)return 1;
        SetEvent(e);CloseHandle(e);return 0;
    }
    long seconds=900;
    if(argc!=1){
        if(argc!=3||string(argv[1])!="--seconds"||(seconds=strtol(argv[2],nullptr,10))<1||seconds>86400){
            puts("Observer [--seconds 1..86400] | --stop");return 2;
        }
    }
    stopEvent=CreateEventW(nullptr,TRUE,FALSE,stopName);
    if(!stopEvent||GetLastError()==ERROR_ALREADY_EXISTS){puts("Observer already running or unavailable");return 3;}
    SetConsoleCtrlHandler(ctrl,TRUE);
    using DpiAware=BOOL(WINAPI*)(HANDLE);
    auto dpi=(DpiAware)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext");
    if(!dpi||!dpi((HANDLE)-4)){puts("Per-monitor DPI v2 unavailable");return 4;}
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=onMessage;wc.lpszClassName=L"MoreScreenPlayfixObserver";
    if(!RegisterClassW(&wc)||!CreateWindowW(wc.lpszClassName,L"",0,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr))return 5;
    CreateDirectoryA("logs",nullptr);
    string dir="logs/"+stamp()+"-"+to_string(GetCurrentProcessId());
    if(!CreateDirectoryA(dir.c_str(),nullptr))return 6;
    auto openLog=[&](string file,const char* header){
        FILE* f=fopen((dir+"/"+file+".csv").c_str(),"wb");
        if(!f){perror("log");exit(7);}
        fprintf(f,"%s\n",header);return f;
    };
    FILE* displays=openLog("displays","layout,monitor,source,x,y,w,h,work_x,work_y,work_w,work_h,dpi,primary");
    FILE* frames=openLog("frames","frame,ms,local,layout,reason,windows,scan_ms");
    FILE* windows=openLog("windows","frame,hwnd,pid,app,state,monitor,x,y,w,h,rel_x,rel_y");
    printf("Read-only observer: %s (%ld seconds)\n",dir.c_str(),seconds);fflush(stdout);
    auto start=GetTickCount64(),finish=start+seconds*1000,fast=start,next=start,heartbeat=start;
    int layoutId=0,frame=0;
    string previous;map<UINT_PTR,string> last;
    while(WaitForSingleObject(stopEvent,0)==WAIT_TIMEOUT){
        MSG msg;
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
        auto now=GetTickCount64();if(now>=finish)break;
        if(now<next&&!notified){
            MsgWaitForMultipleObjects(1,&stopEvent,FALSE,(DWORD)min(next-now,finish-now),QS_ALLINPUT);
            continue;
        }
        bool notice=notified;notified=false;
        vector<Screen> screens;string current=layout(screens);
        next=now+300;
        if(screens.empty())continue;
        bool changed=current!=previous;
        if(changed||notice)fast=now+4000;
        if(now<fast)next=now+100;
        if(changed){
            ++layoutId;istringstream input(current);string line;
            while(getline(input,line))fprintf(displays,"%d,%s\n",layoutId,line.c_str());
            previous=current;fflush(displays);
        }
        Snapshot snap{&screens,{}};
        EnumWindows(collectWindow,(LPARAM)&snap);
        if(changed||notice||snap.rows!=last||now>=heartbeat){
            ++frame;
            for(auto& p:snap.rows)fprintf(windows,"%d,%s\n",frame,p.second.c_str());
            fflush(windows);
            fprintf(frames,"%d,%llu,%s,%d,%s,%zu,%llu\n",frame,now-start,stamp().c_str(),layoutId,
                changed?"layout":notice?"notice":snap.rows!=last?"window":"heartbeat",snap.rows.size(),GetTickCount64()-now);
            fflush(frames);last.swap(snap.rows);heartbeat=now+1000;
        }
    }
    fclose(frames);fclose(windows);fclose(displays);
    printf("Saved %d frames, %d layouts\n",frame,layoutId);
}
