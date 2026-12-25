#pragma once
// Both processes use the same Windows performance counter.
namespace timing {
inline long long us(){
    static const auto hz=[](){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return f.QuadPart;}();
    LARGE_INTEGER t;QueryPerformanceCounter(&t);
    return (t.QuadPart/hz)*1000000LL+(t.QuadPart%hz)*1000000LL/hz;
}
struct Point {long long at;const char* stage; HWND h; int x,y,w,hgt;};
static vector<Point> points;
static FILE* output=nullptr;
static long long endAt=0;
inline bool start(const string& path){
    output=fopen(path.c_str(),"wb");
    if(!output)return false;
    endAt=us()+900000000LL;
    points.reserve(256);
    fprintf(output,"us,stage,hwnd,x,y,w,h\n");
    return true;
}
inline void mark(const char* stage,HWND h=nullptr,int x=0,int y=0,int w=0,int height=0){
    if(output)points.push_back({us(),stage,h,x,y,w,height});
}
inline void flush(){
    if(!output||points.empty())return;
    for(auto& p:points)
        fprintf(output,"%lld,%s,%llu,%d,%d,%d,%d\n",p.at,p.stage,
            (unsigned long long)(UINT_PTR)p.h,p.x,p.y,p.w,p.hgt);
    points.clear();fflush(output);
    if(us()>=endAt){fclose(output);output=nullptr;}
}
}
