#define FIX_TEST
#include "Fix.cpp"
#include <cassert>

static void testDispatch(){
    dispatchByPid({},[](size_t){assert(false);});
    vector<DWORD> ids;
    for(int i=0;i<96;i++)ids.push_back(i%8);
    volatile LONG active=0,peak=0;
    LONG visits[96]={};
    LONG order[8]={};
    dispatchByPid(ids,[&](size_t i){
        LONG n=InterlockedIncrement(&active);
        LONG old=InterlockedCompareExchange(&peak,0,0);
        while(n>old && InterlockedCompareExchange(&peak,n,old)!=old)
            old=InterlockedCompareExchange(&peak,0,0);
        assert(InterlockedIncrement(&visits[i])==1);
        assert(InterlockedIncrement(&order[ids[i]])==LONG(i/8+1));
        Sleep(2);
        InterlockedDecrement(&active);
    });
    assert(active==0 && peak<=4);
    for(auto n:visits)assert(n==1);
    printf("PASS: ordered process groups, 96 jobs, peak concurrency %ld\n",long(peak));
    // Synthetic process groups exercise cross-thread asynchronous placement.
    HWND foreground=GetForegroundWindow();
    vector<HWND> windows;
    for(int i=0;i<8;++i){
        windows.push_back(CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,
            40,40,300,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr));
        assert(windows.back());
    }
    dispatchByPid({1,2,3,4,5,6,7,8},[&](size_t i){
        assert(place(windows[i],{80+int(i),100,250,150},true));
    });
    MSG msg;
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
    for(size_t i=0;i<windows.size();++i){
        RECT r{};assert(GetWindowRect(windows[i],&r));
        assert(r.left==80+int(i)&&r.top==100&&r.right-r.left==250&&r.bottom-r.top==150);
        assert(!IsWindowVisible(windows[i]));
        DestroyWindow(windows[i]);
    }
    assert(GetForegroundWindow()==foreground);
    puts("PASS: eight hidden Windows targets, no activation");
}

int main(){
    testDispatch();
    Layout a={{"main",{{0,0,1920,1080},96,true}},
              {"left",{{-1600,-50,1600,900},144,false}},
              {"bottom",{{0,1080,1920,1080},120,false}}};
    Layout b=a;
    b["main"].area={0,0,1280,960};
    b["bottom"].area.y=960;
    b["left"].area.y=-200;
    Box start{100,1200,800,400}, end{100,1080,800,400}, dest{};
    assert(plan(a,b,"bottom",start,start,dest)==Move && dest==end);
    assert(plan(a,b,"bottom",start,end,dest)==AlreadyThere);
    assert(plan(b,b,"bottom",end,end,dest)==Skip);
    assert(plan(b,a,"bottom",end,end,dest)==Move && dest==start);
    Box manual{200,1200,800,400};
    assert(plan(a,b,"bottom",start,manual,dest)==Changed);
    assert(plan(b,a,"bottom",manual,manual,dest)==Move && dest.y==1320);
    Box neg{-1500,0,500,300};
    assert(plan(a,b,"left",neg,neg,dest)==Move && dest.y==-150);
    assert(anchor(a,{0,0,640,480}).empty());
    assert(anchor(a,{-20,0,40,40}).empty());
    assert(anchor(a,a.at("left").area)=="left");
    assert(anchor(a,a.at("main").area).empty());
    auto changed=b;changed["bottom"].dpi=96;
    assert(plan(a,changed,"bottom",start,start,dest)==Skip);
    changed=b;changed.erase("left");assert(!compatible(a,changed));
    changed=b;changed["left"].primary=true;assert(!compatible(a,changed));

    Layout wide={{"primary",{{0,0,1920,1080},96,true}},{"other",{{1920,37,1680,1050},96,false}}};
    Layout small=wide;small["primary"].area={0,0,1280,960};small["other"].area.x=1280;
    Box video=wide.at("other").area,videoSmall=small.at("other").area;
    assert(anchor(wide,video)=="other");
    assert(plan(wide,small,"other",video,video,dest)==Move && dest==videoSmall);
    assert(plan(small,wide,"other",videoSmall,videoSmall,dest)==Move && dest==video);
    assert(plan(wide,small,"other",video,videoSmall,dest)==AlreadyThere);
    assert(plan(wide,small,"other",video,{1920,38,1680,1049},dest)==Changed);
    auto resized=small;resized["other"].area.h--;
    assert(plan(wide,resized,"other",video,video,dest)==Skip);
    assert(plan(wide,small,"primary",wide.at("primary").area,wide.at("primary").area,dest)==Skip);
    puts("PASS: secondary fullscreen round trip and primary exclusion");
    wide["laptop"]={{3600,-183,2560,1600},144,false};
    small["laptop"]={{2960,-183,2560,1600},144,false};
    Box client{4240,-183,1922,1200},shifted{3600,-183,1922,1200};
    assert(anchor(wide,client)=="laptop");
    assert(plan(wide,small,"laptop",client,client,dest)==Move && dest==shifted);
    assert(plan(small,wide,"laptop",shifted,shifted,dest)==Move && dest==client);
    assert(anchor(wide,{4240,-183,1924,1200}).empty());
    assert(anchor(wide,{3500,37,1200,750}).empty());
    assert(plan(wide,small,"laptop",client,shifted,dest)==AlreadyThere);
    puts("PASS: 150% DPI, two-pixel overhang, no double move");
    assert(!expandingPrimary(wide,small)&&expandingPrimary(small,wide));
    assert(!expandingPrimary(wide,wide)&&!expandingPrimary({},wide));
    // Steam, V2.6 round 6. Timeout at 1217 ms, bounds changed after 1948 ms.
    Window steam{42,1,{0,1,1920,1078},"",true};
    Window shrunk=steam;shrunk.box={0,1,1280,958};
    Saved savedSteam{steam,shrunk.box,wide};
    Pending shrink{steam,shrunk.box,0,false};
    assert(string(shrink.verdict(&steam,false,1217))=="not-verified");
    assert(savedSteam.observe(steam,small,1217)==Recovery::Wait);
    auto delayed=savedSteam;
    assert(savedSteam.observe(shrunk,small,1948)==Recovery::Wait);
    assert(savedSteam.observe(shrunk,wide,3048)==Recovery::Restore);
    assert(savedSteam.original.box==steam.box);
    assert(savedSteam.observe(steam,wide,3100)==Recovery::Drop);
    assert(delayed.observe(steam,wide,1500)==Recovery::Wait);
    auto expired=delayed;
    assert(delayed.observe(shrunk,wide,1948)==Recovery::Restore);
    assert(expired.observe(shrunk,wide,6501)==Recovery::Drop);
    Window moved=shrunk;moved.box.x+=10;
    assert(delayed.observe(moved,wide,2200)==Recovery::Drop);
    moved=shrunk;moved.pid++;
    assert(delayed.observe(moved,wide,2200)==Recovery::Drop);
    moved=shrunk;moved.zoom=false;
    assert(delayed.observe(moved,wide,2200)==Recovery::Drop);
    assert(expired.observe(steam,small,1600)==Recovery::Drop);
    puts("PASS: hybrid direction, Steam timeout, post-return shrink, expiry and user changes");
    assert(primaryTarget(wide,small,{860,172,1060,720},false,dest));
    assert((dest==Box{220,172,1060,720}));
    assert(primaryTarget(wide,small,{443,12,1296,968},true,dest));
    assert((dest==Box{0,0,1280,960}));
    assert(!primaryTarget(wide,small,{443,12,1296,968},false,dest));
    assert(!primaryTarget(wide,small,{0,0,1280,960},true,dest));
    assert(!primaryTarget(wide,small,{1100,0,1200,800},true,dest));
    assert(!primaryTarget(wide,small,{100,100,500,500},true,dest));
    Box full{0,0,1920,1080},border{-8,-8,1936,1096};
    assert(maxTarget(wide,small,full,full,dest)&&(dest==Box{0,0,1280,960}));
    assert(maxTarget(wide,small,border,border,dest)&&(dest==Box{-8,-8,1296,976}));
    assert(!maxTarget(wide,small,border,{-8,-8,1296,976},dest));
    assert(!maxTarget(small,wide,full,full,dest));
    assert(!maxTarget(wide,small,start,start,dest));
    assert(maxTarget(a,b,full,full,dest));
    auto noSpill=small;noSpill["other"].area.x=1920;
    assert(!maxTarget(wide,noSpill,border,border,dest));
    // Slow restore from the V2.4 trace, plus cancellation and timeout boundaries.
    Window temp{1,2,{0,0,1280,960},"",false};
    Pending slow{temp,{443,12,1296,968},100,true};
    Window restored=temp;restored.box=slow.target;
    assert(!slow.verdict(&temp,false,1300));
    assert(string(slow.verdict(&restored,false,1491))=="verified-late");
    assert(string(slow.verdict(&restored,false,300))=="verified");
    assert(string(slow.verdict(&temp,false,3100))=="not-verified");
    assert(string(slow.verdict(&temp,true,300))=="superseded");
    assert(string(slow.verdict(nullptr,false,300))=="unavailable");
    Window other=temp;other.box.x++;
    assert(string(slow.verdict(&other,false,300))=="changed");
    other=temp;other.zoom=true;
    assert(string(slow.verdict(&other,false,300))=="unavailable");
    assert(slow.interval(120)<slow.interval(500)&&slow.interval(500)<slow.interval(1500));
    slow.restoring=false;
    assert(string(slow.verdict(&temp,false,1300))=="not-verified");
    puts("PASS: late restore, backoff, timeout, user changes and rapid switches");
    // Exercise the real Windows API on a private, never-shown test window.
    HWND foreground=GetForegroundWindow();
    HWND test=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,40,40,300,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(test);
    RECT r{};assert(place(test,{80,100,1,1})&&GetWindowRect(test,&r));
    assert(r.left==80 && r.top==100 && r.right-r.left==300 && r.bottom-r.top==200);
    assert(GetForegroundWindow()==foreground && !IsWindowVisible(test));
    Box home{80,100,300,200};
    assert(place(test,{0,0,250,150},true)&&GetWindowRect(test,&r));
    assert(r.left==0&&r.top==0&&r.right==250&&r.bottom==150);
    assert(place(test,home,true)&&GetWindowRect(test,&r));
    assert(r.left==80&&r.top==100&&r.right==380&&r.bottom==300);
    DestroyWindow(test);
    test=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_OVERLAPPEDWINDOW|WS_MAXIMIZE,
                        40,40,600,400,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(test&&IsZoomed(test)&&!IsWindowVisible(test));
    WINDOWPLACEMENT orig{},after{};orig.length=after.length=sizeof(orig);
    assert(GetWindowPlacement(test,&orig)&&GetWindowRect(test,&r));
    Box base{r.left,r.top,r.right-r.left,r.bottom-r.top};
    assert(place(test,{0,0,1280,960},true)&&IsZoomed(test));
    assert(GetWindowRect(test,&r)&&r.right==1280&&r.bottom==960);
    assert(place(test,base,true)&&IsZoomed(test)&&GetWindowPlacement(test,&after));
    assert(EqualRect(&orig.rcNormalPosition,&after.rcNormalPosition));
    assert(!IsWindowVisible(test)&&GetForegroundWindow()==foreground);
    DestroyWindow(test);
    puts("PASS: maximized bounds, normal placement and no activation");
    puts("PASS: layout policy, no resize, no activation");

    // Feed an arbitrary sequence of display and window snapshots over stdin.
    int n,k;Layout previous;Windows known;
    while(scanf("%d %d",&n,&k)==2){
        Layout next;
        for(int j=0;j<n;j++){
            char id[128];int primary;Display s{};
            assert(scanf("%127s%d%d%d%d%u%d",id,&s.area.x,&s.area.y,&s.area.w,&s.area.h,&s.dpi,&primary)==7);
            s.primary=primary;next[id]=s;
        }
        Windows current;
        for(int j=0;j<k;j++){
            unsigned long long id;Box actual{};
            assert(scanf("%llu%d%d%d%d",&id,&actual.x,&actual.y,&actual.w,&actual.h)==5);
            HWND key=(HWND)(UINT_PTR)id;
            Window w{};w.box=actual;
            auto it=known.find(key);
            if(it==known.end())w.screen=anchor(next,actual);
            else{
                w.screen=it->second.screen;
                Box target{};
                // Simulate windows retaining the coordinates from the previous correction.
                w.box=it->second.box;
                if(plan(previous,next,w.screen,w.box,w.box,target)==Move){
                    printf("move %llu %d %d\n",id,target.x,target.y);
                    w.box=target;
                }
            }
            current[key]=w;
        }
        previous=next;known.swap(current);
    }
}
