#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include "capture.h"
#include "client_frame.h"
#include "overlay.h"
using Microsoft::WRL::ComPtr;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);

static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(ImGui_ImplWin32_WndProcHandler(h,msg,w,l)) return 1;
    if(msg==WM_CLOSE){ PostQuitMessage(0); return 0; }
    return DefWindowProcW(h,msg,w,l);
}
static BOOL CALLBACK findGame(HWND h,LPARAM param){
    if(!IsWindowVisible(h)||GetWindow(h,GW_OWNER)) return TRUE;
    DWORD id; GetWindowThreadProcessId(h,&id);
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,id);
    if(!process) return TRUE;
    wchar_t path[32768]; DWORD n=std::size(path);
    bool found=QueryFullProcessImageNameW(process,0,path,&n) && !_wcsicmp(std::filesystem::path(path).filename().c_str(),L"GhostOfTsushima.exe");
    CloseHandle(process);
    if(found) *reinterpret_cast<HWND*>(param)=h;
    return !found;
}
static void check(HRESULT hr){ if(FAILED(hr)) throw std::runtime_error("Direct3D initialization or resize failed"); }
static int run(HINSTANCE inst){
    ImGui_ImplWin32_EnableDpiAwareness();
    HWND game=nullptr; EnumWindows(findGame,reinterpret_cast<LPARAM>(&game));
    if(!game) throw std::runtime_error("Open Ghost of Tsushima first, then start Field Notes.");
    Overlay app;
    wchar_t exe[32768]; GetModuleFileNameW(nullptr,exe,std::size(exe));
    app.dir=std::filesystem::path(_wgetenv(L"LOCALAPPDATA"))/"GOT_menu";
    std::filesystem::create_directories(app.dir);
    app.sites=load(std::filesystem::path(exe).parent_path()/"data/locations.csv",app.dir/"progress.txt");
    Capture capture;
    bool capturing=capture.start(game);
    ULONGLONG retryAt=GetTickCount64()+3000;
    WNDCLASSW wc{}; wc.lpfnWndProc=proc; wc.hInstance=inst; wc.lpszClassName=L"FieldNotes"; wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    RegisterClassW(&wc);
    const DWORD flags=WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TOPMOST;
    HWND window=CreateWindowExW(flags|WS_EX_TRANSPARENT,wc.lpszClassName,L"Field Notes",WS_POPUP,0,0,64,64,nullptr,nullptr,inst,nullptr);
    if(!window||!SetLayeredWindowAttributes(window,RGB(0,0,0),0,LWA_COLORKEY)) throw std::runtime_error("Cannot create overlay");
    DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferCount=2; desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.OutputWindow=window; desc.SampleDesc.Count=1; desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> swap; ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx;
    check(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&desc,&swap,&dev,nullptr,&ctx));
    ComPtr<ID3D11RenderTargetView> target;
    ImGui::CreateContext(); auto& io=ImGui::GetIO(); io.IniFilename=nullptr;
    io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf",17);
    ImGui_ImplWin32_Init(window); ImGui_ImplDX11_Init(dev.Get(),ctx.Get()); app.init();
    int w=0,h=0; bool listening=false; ULONGLONG last=0,attempt=0;
    std::vector<unsigned char> pixels;
    DWORD gamePid=0; GetWindowThreadProcessId(game,&gamePid);
    HANDLE lifetime=OpenProcess(SYNCHRONIZE,FALSE,gamePid);
    ULONGLONG lostAt=0;
    bool fallbackKey=false;
    while(!app.quit){
        MSG msg; bool toggle=false,openChecklist=false;
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT) app.quit=true;
            if(msg.message==WM_HOTKEY && msg.hwnd==window){
                if(msg.wParam==4) openChecklist=true;
                else toggle=true;
            }
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
        // Some display-mode switches replace the top-level HWND entirely.
        DWORD currentPid=0; GetWindowThreadProcessId(game,&currentPid);
        if(currentPid!=gamePid || !IsWindowVisible(game)){
            if(!lostAt) lostAt=GetTickCount64();
            if(lifetime ? WaitForSingleObject(lifetime,0)==WAIT_OBJECT_0 : GetTickCount64()-lostAt>30000) break;
            if(fallbackKey){ UnregisterHotKey(window,4); fallbackKey=false; }
            ShowWindow(window,SW_HIDE); app.menu=false; app.reset();
            SetWindowLongPtrW(window,GWL_EXSTYLE,flags|WS_EX_TRANSPARENT);
            if(listening){ for(int id:{1,2,3}) UnregisterHotKey(window,id); listening=false; }
            HWND replacement=nullptr; EnumWindows(findGame,reinterpret_cast<LPARAM>(&replacement));
            DWORD pid=0; GetWindowThreadProcessId(replacement,&pid);
            if(!replacement || pid!=gamePid){ Sleep(100); continue; }
            game=replacement; capturing=false; retryAt=last=0; toggle=false;
        }
        lostAt=0;
        // Don't take over ordinary shortcuts in other applications. Reserve
        // a separate recovery chord only while the game is minimized.
        if(IsIconic(game)){
            if(!fallbackKey) fallbackKey=RegisterHotKey(window,4,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'M');
            if(openChecklist){
                if(app.menu && GetForegroundWindow()==window) toggle=true;
                else {
                    app.menu=true; toggle=false;
                    SetWindowLongPtrW(window,GWL_EXSTYLE,flags);
                    ShowWindow(window,SW_SHOW); SetForegroundWindow(window);
                }
            }
        } else if(fallbackKey){ UnregisterHotKey(window,4); fallbackKey=false; }
        HWND fg=GetForegroundWindow();
        const bool detached=app.menu && fg==window && IsIconic(game);
        if((fg!=game && fg!=window)||(IsIconic(game)&&!detached)){
            if(listening){
                for(int id:{1,2,3}) UnregisterHotKey(window,id);
                listening=false;
            }
            ShowWindow(window,SW_HIDE); app.menu=false; app.reset();
            SetWindowLongPtrW(window,GWL_EXSTYLE,flags|WS_EX_TRANSPARENT); Sleep(100); continue;
        }
        RECT r{}; GetClientRect(game,&r); POINT origin{}; ClientToScreen(game,&origin);
        if(detached){
            MONITORINFO info{sizeof(MONITORINFO)};
            if(!GetMonitorInfoW(MonitorFromWindow(game,MONITOR_DEFAULTTONEAREST),&info)) continue;
            const auto area=info.rcWork;
            origin={area.left,area.top};
            r={0,0,area.right-area.left,area.bottom-area.top};
        }
        if(r.right<=0||r.bottom<=0){ ShowWindow(window,SW_HIDE); app.reset(); Sleep(50); continue; }
        if(w!=r.right||h!=r.bottom){
            w=r.right; h=r.bottom; app.reset();
            // Learned icon templates are fixed physical pixels, not map units.
            app.markers.types.clear();
            ctx->OMSetRenderTargets(0,nullptr,nullptr); target.Reset();
            check(swap->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0));
            ComPtr<ID3D11Texture2D> back; check(swap->GetBuffer(0,IID_PPV_ARGS(&back)));
            check(dev->CreateRenderTargetView(back.Get(),nullptr,&target));
        }
        // Queue short key taps even while OpenCV is processing a frame.
        if(!listening){
            bool f4=RegisterHotKey(window,1,MOD_NOREPEAT,VK_F4);
            bool ctrlM=RegisterHotKey(window,2,MOD_CONTROL|MOD_NOREPEAT,'M');
            RegisterHotKey(window,3,MOD_NOREPEAT,VK_INSERT);
            if(!f4 && !ctrlM) throw std::runtime_error("F4 and Ctrl+M are both in use. Free a shortcut and restart Field Notes.");
            listening=true;
        }
        if(toggle){
            app.menu=!app.menu;
            SetWindowLongPtrW(window,GWL_EXSTYLE,flags|(app.menu?0:WS_EX_TRANSPARENT));
            if(app.menu) ShowWindow(window,SW_SHOW);
            if(!app.menu && detached){
                ShowWindow(window,SW_HIDE);
                ShowWindowAsync(game,SW_RESTORE);
            }
            SetForegroundWindow(app.menu?window:game);
            if(detached) continue;
        }
        auto now=GetTickCount64();
        if(!detached && now-attempt>=100){
            attempt=now; int fw=0,fh=0;
            if(!capturing && now>=retryAt){
                capturing=capture.start(game); retryAt=now+3000;
            }
            if(capturing && capture.poll(pixels,fw,fh)){
                last=now;
                cv::Mat client;
                if(fw>0 && fh>0 && pixels.size()==size_t(fw)*fh*4)
                    client=clientFrame(game,cv::Mat(fh,fw,CV_8UC4,pixels.data()));
                if(client.cols==w && client.rows==h) app.update(client);
                else { app.reset(); app.status="Waiting for the game window to finish resizing."; }
            } else if(capturing && !capture.error().empty()){
                capturing=false; retryAt=now+3000;
            }
        }
        if(detached || GetTickCount64()-last>450){
            app.reset();
            app.status=detached?"Game minimized. Checklist only. Ctrl+M returns to the game.":
                "Checklist only. Waiting for game frames. "+capture.error();
        }
        // Alignment can take several frames. Don't show a stale overlay on a
        // different app or at the old origin after moving/resizing the game.
        HWND active=GetForegroundWindow(); RECT fresh{}; POINT pos{};
        if((active!=game && active!=window) || (!detached &&
           (!GetClientRect(game,&fresh) || !ClientToScreen(game,&pos) || IsIconic(game) ||
            fresh.right!=w || fresh.bottom!=h || origin.x!=pos.x || origin.y!=pos.y))){
            if(!app.menu) ShowWindow(window,SW_HIDE);
            app.reset(); continue;
        }
        if(!app.menu&&!app.lock){ShowWindow(window,SW_HIDE);Sleep(25);continue;}
        SetWindowPos(window,HWND_TOPMOST,origin.x,origin.y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame(); app.draw(); ImGui::Render();
        const float black[4]={}; ctx->OMSetRenderTargets(1,target.GetAddressOf(),nullptr); ctx->ClearRenderTargetView(target.Get(),black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData()); check(swap->Present(1,0)); Sleep(8);
    }
    if(lifetime) CloseHandle(lifetime);
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(); DestroyWindow(window); return 0;
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR,int){
    try {return run(inst);} catch(const std::exception& e){ MessageBoxA(nullptr,e.what(),"Field Notes",MB_ICONERROR); return 1; }
}
