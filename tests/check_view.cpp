#include "capture.h"
#include "registration.h"
#include <filesystem>
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
    if(argc!=2) return 1;
    HWND h=(HWND)std::strtoull(argv[1],nullptr,10);
    DWORD pid=0;GetWindowThreadProcessId(h,&pid);
    HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    wchar_t path[32768];DWORD n=32768;
    if(!p||!QueryFullProcessImageNameW(p,0,path,&n))return 2;
    CloseHandle(p);
    if(_wcsicmp(std::filesystem::path(path).filename().c_str(),L"GhostOfTsushima.exe"))return 3;
    std::ifstream file(std::filesystem::path(_wgetenv(L"LOCALAPPDATA"))/"GOT_menu/Tsushima.ref",std::ios::binary);
    int fields[6];if(!file.read((char*)fields,sizeof fields))return 4;
    auto [w,height,x,y,a,b]=fields;
    if(w!=1920||height!=1080)return 5;
    cv::Mat ref(height,w,CV_8UC4);if(!file.read((char*)ref.data,w*height*4))return 6;
    Registration reg;reg.add("Tsushima",ref,{x,y,a,b});
    Capture cap;if(!cap.start(h)){std::cerr<<cap.error();return 7;}
    std::vector<unsigned char> pixels;int count=0,success=0;
    for(int i=0;i<200&&count<3;i++){
        int fw,fh;if(!cap.poll(pixels,fw,fh)){Sleep(20);continue;}
        count++;auto start=GetTickCount64();auto pose=reg.locate(cv::Mat(fh,fw,CV_8UC4,pixels.data()));
        std::cout<<GetTickCount64()-start<<" ms: ";
        if(!pose){std::cout<<"not aligned\n";continue;}
        std::cout<<pose->island<<" scale="<<pose->scale<<" dx="<<pose->dx<<" dy="<<pose->dy<<"\n";success++;
    }
    return success>=2?0:8;
}
