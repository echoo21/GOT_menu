#include "capture.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
int main(int argc,char** argv){
    if(argc!=3) return 1;
    SetProcessDPIAware();
    HWND h=(HWND)std::strtoull(argv[1],nullptr,10);
    DWORD pid=0; GetWindowThreadProcessId(h,&pid);
    if(!pid || pid!=std::strtoul(argv[2],nullptr,10)) return 2;
    wchar_t path[32768]; DWORD len=32768;
    HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!p||!QueryFullProcessImageNameW(p,0,path,&len)) return 3;
    CloseHandle(p);
    auto name=wcsrchr(path,L'\\');
    if(!name||_wcsicmp(name+1,L"GhostOfTsushima.exe")) return 4;
    RECT r{};GetClientRect(h,&r);
    printf("client %ld x %ld, minimized %d\n",r.right,r.bottom,IsIconic(h));
    Capture c;
    if(!c.start(h)){puts(c.error().c_str());return 5;}
    int w=0,height=0; std::vector<unsigned char> pixels;
    for(int i=0;i<200;i++){
        if(c.poll(pixels,w,height)){
            int lo=255,hi=0; long long sum=0;
            for(size_t j=1;j<pixels.size();j+=4){int v=pixels[j];lo=std::min(lo,v);hi=std::max(hi,v);sum+=v;}
            printf("frame %d x %d, green range %d..%d, mean %.1f\n",w,height,lo,hi,double(sum)/w/height);
            if(hi-lo>30){
                if(GetEnvironmentVariableW(L"FIELD_NOTES_SNAPSHOT",nullptr,0)){
                    auto file=CreateFileW(L"map-calibration.bmp",GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
                    if(file==INVALID_HANDLE_VALUE) return 7;
                    BITMAPFILEHEADER header{}; header.bfType=0x4d42; header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER); header.bfSize=header.bfOffBits+pixels.size();
                    BITMAPINFOHEADER info{}; info.biSize=sizeof(info); info.biWidth=w; info.biHeight=-height; info.biPlanes=1; info.biBitCount=32;
                    DWORD written;
                    bool ok=WriteFile(file,&header,sizeof(header),&written,nullptr)&&WriteFile(file,&info,sizeof(info),&written,nullptr)&&WriteFile(file,pixels.data(),pixels.size(),&written,nullptr)&&written==pixels.size();
                    CloseHandle(file); if(!ok) return 8;
                }
                return 0;
            }
        }
        Sleep(20);
    }
    puts(c.error().c_str());return 6;
}
