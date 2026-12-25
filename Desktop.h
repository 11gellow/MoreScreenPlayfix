#pragma once
#define UNICODE
#define _UNICODE
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

static string utf8(const wstring& s){
    int len=WideCharToMultiByte(CP_UTF8,0,s.data(),s.size(),nullptr,0,nullptr,nullptr);
    string out(len,' ');
    if(len) WideCharToMultiByte(CP_UTF8,0,s.data(),s.size(),&out[0],len,nullptr,nullptr);
    return out;
}
static string quotedName(wstring s){
    if(!s.empty() && wcschr(L"=+-@",s.front())) s=L"'"+s;
    string out="\"";
    for(char ch:utf8(s)){if(ch=='"')out+='"';out+=ch;}
    return out+'"';
}
static string identity(const wstring& path){
    unsigned long long hash=14695981039346656037ULL;
    for(wchar_t ch:path){hash^=towlower(ch);hash*=1099511628211ULL;}
    ostringstream out;out<<"m"<<hex<<hash;return out.str();
}
struct Screen { HMONITOR h; MONITORINFOEXW info; string id; UINT dpi; };
static BOOL CALLBACK collect(HMONITOR h,HDC,LPRECT,LPARAM ptr){
    MONITORINFOEXW m{};m.cbSize=sizeof(m);
    if(!GetMonitorInfoW(h,&m))return TRUE;
    DISPLAY_DEVICEW d{};d.cb=sizeof(d);
    string id;
    if(EnumDisplayDevicesW(m.szDevice,0,&d,EDD_GET_DEVICE_INTERFACE_NAME) && d.DeviceID[0])
        id=identity(d.DeviceID);
    else id="fallback-"+utf8(m.szDevice);
    using DpiFn=HRESULT(WINAPI*)(HMONITOR,int,UINT*,UINT*);
    static auto dpiFn=(DpiFn)GetProcAddress(LoadLibraryW(L"shcore.dll"),"GetDpiForMonitor");
    UINT x=0,y=0;
    if(dpiFn) dpiFn(h,0,&x,&y);
    reinterpret_cast<vector<Screen>*>(ptr)->push_back({h,m,id,x});
    return TRUE;
}
static string rect(RECT r){
    ostringstream out;out<<r.left<<','<<r.top<<','<<r.right-r.left<<','<<r.bottom-r.top;
    return out.str();
}
[[maybe_unused]] static string layout(vector<Screen>& screens){
    EnumDisplayMonitors(nullptr,nullptr,collect,(LPARAM)&screens);
    sort(screens.begin(),screens.end(),[](const Screen&a,const Screen&b){return a.id<b.id;});
    ostringstream out;
    for(auto& s:screens)
        out<<s.id<<','<<utf8(s.info.szDevice)<<','<<rect(s.info.rcMonitor)<<','
           <<rect(s.info.rcWork)<<','<<s.dpi<<','<<(s.info.dwFlags&1)<<'\n';
    return out.str();
}
static map<DWORD,string> names;
static string appName(DWORD pid){
    if(names.count(pid))return names[pid];
    wstring name=L"unknown";
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(h){
        wchar_t buf[4096];DWORD size=4096;
        if(QueryFullProcessImageNameW(h,0,buf,&size)){
            name.assign(buf,size);name=name.substr(name.find_last_of(L"\\/")+1);
        }
        CloseHandle(h);
    }
    return names[pid]=quotedName(name);
}
static string stamp(){
    SYSTEMTIME t;GetLocalTime(&t);char b[64];
    sprintf(b,"%04d%02d%02d-%02d%02d%02d-%03d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    return b;
}
