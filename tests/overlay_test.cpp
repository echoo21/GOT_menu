#include "overlay.h"
#include <imgui.h>
int main(int argc,char** argv){
    if(argc!=2) return 1;
    ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.DisplaySize={1280,720};
    unsigned char* pixels; int w,h; io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    Overlay app;
    app.dir="unused-test-profile";
    app.sites=load(argv[1],app.dir/"progress.txt");
    app.init(); app.menu=true;
    auto render=[&](){ImGui::NewFrame(); app.draw(); ImGui::Render(); return ImGui::GetDrawData()->TotalVtxCount;};
    if(render()==0) return 2;
    app.menu=false;
    if(render()!=0) return 3;
    app.sites.front().x=800; app.sites.front().y=400;
    app.lock=Match{"Tsushima",1,0,0};
    if(render()==0) return 4;
    app.hideDone=true; app.sites.front().manual=1;
    if(render()!=0) return 5;
    app.reset(); app.hideDone=false;
    if(render()!=0) return 6;
    ImGui::DestroyContext();
}
