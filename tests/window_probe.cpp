// Optional interactive-desktop smoke test. Captures only its own test window.
#include "capture.h"
#include "client_frame.h"
#include <iostream>
#include <future>
static int probe(HWND h);
int main(){
    SetProcessDPIAware();
    WNDCLASSW wc{}; wc.hInstance=GetModuleHandleW(nullptr); wc.lpfnWndProc=DefWindowProcW;
    wc.lpszClassName=L"FieldNotesDisplayProbe";
    wc.hbrBackground=CreateSolidBrush(RGB(41,121,212));
    if(!RegisterClassW(&wc)) return 1;
    HWND h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"Field Notes display check",WS_OVERLAPPEDWINDOW,120,120,480,320,nullptr,nullptr,wc.hInstance,nullptr);
    if(!h) return 2;
    ShowWindow(h,SW_SHOWNOACTIVATE); UpdateWindow(h);
    auto task=std::async(std::launch::async,probe,h);
    auto start=GetTickCount64();
    while(task.wait_for(std::chrono::milliseconds(5))!=std::future_status::ready){
        MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
        if(GetTickCount64()-start>20000){ std::cerr<<"Window test timed out\n"; std::_Exit(9); }
    }
    DestroyWindow(h); UnregisterClassW(wc.lpszClassName,wc.hInstance); DeleteObject(wc.hbrBackground);
    return task.get();
}
static int probe(HWND h){
    std::cout<<std::unitbuf;
    Capture capture; if(!capture.start(h)){std::cerr<<capture.error();return 3;}
    std::vector<unsigned char> pixels;
    for(int mode=0;mode<3;mode++){
        if(mode==2) SetWindowLongPtrW(h,GWL_STYLE,WS_POPUP|WS_VISIBLE);
        SetWindowPos(h,nullptr,120,120,480+mode*70,320+mode*40,SWP_FRAMECHANGED|SWP_NOACTIVATE|SWP_NOZORDER);
        RECT r{}; GetClientRect(h,&r); bool ok=false;
        for(int i=0;i<150&&!ok;i++){
            MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
            if(i%5==0) RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_UPDATENOW);
            Sleep(20); int w=0,height=0;
            if(!capture.poll(pixels,w,height)) continue;
            auto roi=clientFrame(h,cv::Mat(height,w,CV_8UC4,pixels.data()));
            if(roi.cols!=r.right || roi.rows!=r.bottom ||roi.empty()) continue;
            cv::Scalar color=cv::mean(roi);
            ok=std::abs(color[0]-212)<3 && std::abs(color[1]-121)<3 && std::abs(color[2]-41)<3;
            std::cout<<"mode "<<mode<<" frame "<<w<<"x"<<height<<" client "<<roi.size()<<" average "<<color<<'\n';
        }
        if(!ok){std::cerr<<capture.error();return 4+mode;}
    }
    if(capture.start(nullptr) || capture.error().empty()) return 7;
    if(!capture.start(h) || !capture.error().empty()) return 8;
    return 0;
}
