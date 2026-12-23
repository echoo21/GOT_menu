#include "overlay.h"
#include "file_io.h"
#include <windows.h>
#include <imgui.h>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstring>
using namespace ImGui;

// A reference contains just the selected window's BGRA pixels and the map tab rectangle.
static bool reference(const std::filesystem::path& path,cv::Mat& image,cv::Rect& cue,bool write) {
    int fields[]={image.cols,image.rows,cue.x,cue.y,cue.width,cue.height};
    if(write){
        return file_io::atomicReplace(path,[&](const std::filesystem::path& tmp){
            std::ofstream out(tmp,std::ios::binary);
            out.write((char*)fields,sizeof fields).write((char*)image.data,image.total()*4);
            out.close();
            return bool(out);
        });
    }
    std::ifstream in(path,std::ios::binary);
    if(!in.read((char*)fields,sizeof fields)) return false;
    auto [w,h,x,y,a,b]=fields;
    if(w<1||h<1||w>8192||h>4320||x<0||y<0||a<24||b<12||x>w-a||y>h-b) return false;
    cue={x,y,a,b}; image.create(h,w,CV_8UC4);
    return bool(in.read((char*)image.data,image.total()*4));
}
void Overlay::init(){
    for(std::string key:{"Tsushima","Iki"}){
        cv::Mat image; cv::Rect cue;
        if(reference(dir/(key+".ref"),image,cue,false)){
            registration.add(key,image,cue); calibrated.insert(key); referenceSizes[key]=image.size();
        }
    }
    auto& s=GetStyle(); s.WindowPadding={18,16}; s.ItemSpacing={9,8}; s.FramePadding={8,5};
    s.FrameRounding=3; s.WindowRounding=6;
    s.Colors[ImGuiCol_WindowBg]={.065f,.095f,.10f,1};
    s.Colors[ImGuiCol_Text]={.96f,.94f,.86f,1};
    for(auto i:{ImGuiCol_Button,ImGuiCol_FrameBg,ImGuiCol_Header}) s.Colors[i]={.14f,.24f,.24f,1};
    for(auto i:{ImGuiCol_ButtonHovered,ImGuiCol_FrameBgHovered,ImGuiCol_HeaderHovered,ImGuiCol_ButtonActive,ImGuiCol_HeaderActive}) s.Colors[i]={.21f,.39f,.37f,1};
    s.Colors[ImGuiCol_CheckMark]={.98f,.80f,.46f,1};
}
void Overlay::persist(){ notice=save(dir/"progress.txt",sites)?"":"Save failed. Check profile permissions."; }
void Overlay::reset(){ lock.reset(); previous.reset(); frame.release(); corner.reset(); markers.streak.clear(); }
// Compare in calibration pixels, then project back to the physical client.
// Use a centered viewport for wider/taller screens; the map cue and terrain
// still have to agree, so a reflowed UI cannot force a guessed alignment.
std::optional<Match> Overlay::locateClient(const cv::Mat& image){
    std::set<std::pair<int,int>> tried;
    std::optional<Match> result;
    for(const auto& [key,ref]:referenceSizes){
        if(!tried.emplace(ref.width,ref.height).second) continue;
        double ratio=std::min(double(image.cols)/ref.width,double(image.rows)/ref.height);
        int w=cvRound(ref.width*ratio),h=cvRound(ref.height*ratio);
        if(w<1||h<1) continue;
        cv::Rect view((image.cols-w)/2,(image.rows-h)/2,w,h);
        cv::Mat normalized=image(view);
        if(normalized.size()!=ref) cv::resize(normalized,normalized,ref,0,0,ratio>1?cv::INTER_AREA:cv::INTER_LINEAR);
        auto m=registration.locate(normalized);
        if(!m) continue;
        if(result) return std::nullopt;
        m->scale*=ratio; m->dx=m->dx*ratio+view.x; m->dy=m->dy*ratio+view.y;
        result=m;
    }
    return result;
}
void Overlay::update(const cv::Mat& image){
    const auto started=GetTickCount64();
    bool unchanged=frame.size()==image.size() && frame.type()==image.type();
    // Windowed captures are usually a strided ROI inside a larger texture.
    for(int row=0;unchanged && row<image.rows;++row)
        unchanged=std::memcmp(frame.ptr(row),image.ptr(row),image.cols*image.elemSize())==0;
    if(!unchanged) frame=image.clone();
    lock.reset();
    auto next=unchanged?previous:locateClient(frame);
    if(GetTickCount64()-started>450){
        reset(); status="Alignment too slow. Try lowering the resolution."; return;
    }
    if(next && previous && next->island==previous->island &&
        std::abs(next->scale-previous->scale)*std::max(image.cols,image.rows)<3 &&
        std::hypot(next->dx-previous->dx,next->dy-previous->dy)<3) lock=next;
    previous=next;
    if(!lock) markers.streak.clear();
    else if(!markers.types.empty()){
        const double radius=30.0/std::max(lock->scale,1e-9);
        const double cell=radius*(1.0+1e-9);
        std::map<std::pair<int,int>,std::vector<int>> grid;
        for(int i=0;i<(int)sites.size();++i){
            const auto& s=sites[i];
            if(s.island!=lock->island||s.x<0) continue;
            grid[{int(std::floor(s.x/cell)),int(std::floor(s.y/cell))}].push_back(i);
        }
        auto crowded=[&](int index){
            const auto& s=sites[index];
            const int gx=int(std::floor(s.x/cell)), gy=int(std::floor(s.y/cell));
            for(int y=gy-1;y<=gy+1;++y) for(int x=gx-1;x<=gx+1;++x){
                auto bucket=grid.find({x,y});
                if(bucket==grid.end()) continue;
                for(int other:bucket->second) if(other!=index &&
                    std::hypot(s.x-sites[other].x,s.y-sites[other].y)*lock->scale<30) return true;
            }
            return false;
        };
        bool dirty=false;
        for(int i=0;i<(int)sites.size();++i){
            auto& s=sites[i];
            if(s.x<0||s.island!=lock->island||s.observed||s.manual>=0) continue;
            cv::Point p(cvRound(s.x*lock->scale+lock->dx),cvRound(s.y*lock->scale+lock->dy));
            if(crowded(i)) markers.streak.erase(s.id);
            else if(markers.seen(s.id,s.markerType,frame,p)) { s.observed=true; dirty=true; }
        }
        if(dirty) persist();
    }
    status=lock?lock->island+"  /  aligned":next?"Checking alignment...":"Map not aligned. Pins hidden.";
}
static bool contains(std::string label,const char* query){
    std::string q(query);
    auto lower=[](unsigned char c){return std::tolower(c);};
    std::transform(label.begin(),label.end(),label.begin(),lower);
    std::transform(q.begin(),q.end(),q.begin(),lower);
    return label.find(q)!=std::string::npos;
}
void Overlay::draw(){
    const ImVec2 size=GetIO().DisplaySize, mouse=GetMousePos();
    const float width=std::min(390.f,size.x-32);
    if(menu && IsKeyPressed(ImGuiKey_F5,false)) right=!right;
    const float panelX=right?size.x-width-16:16;
    const bool outside=mouse.x<panelX || mouse.x>panelX+width;
    auto* draw=GetBackgroundDrawList();
    std::vector<std::pair<ImVec2,std::vector<int>>> groups;
    if(lock) for(int i=0;i<(int)sites.size();++i){
        auto& s=sites[i];
        if(s.x<0||s.island!=lock->island||(hideDone&&s.done())||(!category.empty()&&category!=s.category)) continue;
        ImVec2 p(float(lock->scale*s.x+lock->dx),float(lock->scale*s.y+lock->dy));
        if(p.x<10||p.x>size.x-10||p.y<10||p.y>size.y-10) continue;
        auto g=std::find_if(groups.begin(),groups.end(),[&](auto& pair){return std::hypot(pair.first.x-p.x,pair.first.y-p.y)<21;});
        if(g==groups.end()) groups.push_back({p,{i}}); else g->second.push_back(i);
    }
    for(auto& [p,ids]:groups){
        auto& site=sites[ids.front()];
        auto text=ids.size()>1?std::to_string(ids.size()):site.done()?"+":site.manual==0?"-":"?";
        draw->AddCircleFilled(p,11,IM_COL32(15,27,29,255));
        draw->AddCircle(p,10,site.done()?IM_COL32(133,225,197,255):IM_COL32(251,211,132,255),24,2);
        auto dim=CalcTextSize(text.c_str());
        draw->AddText({p.x-dim.x/2,p.y-dim.y/2},IM_COL32_WHITE,text.c_str());
        if(menu && std::hypot(mouse.x-p.x,mouse.y-p.y)<12 && outside && mouse.x>=0){
            BeginTooltip(); for(int id:ids) TextUnformatted(sites[id].name.c_str()); EndTooltip();
            if(IsMouseClicked(0)){
                auto it=std::find(ids.begin(),ids.end(),selected);
                selected=it==ids.end()||++it==ids.end()?ids.front():*it; island=site.island;
            }
        }
    }
    if(!menu) return;
    SetNextWindowPos({panelX,16}); SetNextWindowSize({width,size.y-32});
    Begin("Field notes",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_AlwaysVerticalScrollbar);
    ImVec4 gold(.98f,.81f,.51f,1);
    TextColored(gold,"FIELD NOTES    /    %s",island.c_str());
    TextWrapped("%s",status.c_str());
    if(!notice.empty()) TextWrapped("%s",notice.c_str());
    for(auto key:{"Tsushima","Iki"}){
        if(Button(key)){ island=key; selected=-1; category.clear(); corner.reset(); }
        SameLine();
    }
    if(Button("Exit")) quit=true;
    if(!calibrated.contains(island)){
        TextWrapped("Open the map at a wide zoom. Hover over opposite corners of the active Map tab and press F6 then F7 to save this window as a local reference.");
        cv::Point pos((int)mouse.x,(int)mouse.y);
        if(!frame.empty() && (unsigned)pos.x<(unsigned)frame.cols && (unsigned)pos.y<(unsigned)frame.rows){
            if(IsKeyPressed(ImGuiKey_F6,false)) corner=pos;
            if(corner){
                cv::Rect cue(*corner,pos);
                draw->AddRect({float(corner->x),float(corner->y)},mouse,IM_COL32_WHITE);
                if(IsKeyPressed(ImGuiKey_F7,false)){
                    if(cue.width<24||cue.height<12) notice="Select a larger map tab area.";
                    else if(reference(dir/(island+".ref"),frame,cue,true)){
                        registration.add(island,frame,cue); calibrated.insert(island); referenceSizes[island]=frame.size(); notice.clear(); reset();
                    } else notice="Reference not saved. Check existing file and permissions.";
                }
            }
        }
    }
    Separator();
    std::set<std::string> cats; int total=0,done=0,placed=0;
    for(auto& s:sites) if(s.island==island){
        cats.insert(s.category); if(category.empty()||category==s.category){ ++total; done+=s.done(); placed+=s.x>=0; }
    }
    SetNextItemWidth(-1);
    if(BeginCombo("##type",category.empty()?"All activities":category.c_str())){
        if(Selectable("All activities",category.empty())) category.clear();
        for(auto& c:cats) if(Selectable(c.c_str(),category==c)) category=c;
        EndCombo();
    }
    Text("%d / %d tracked complete    %d mapped",done,total,placed);
    Checkbox("Hide completed",&hideDone);
    SetNextItemWidth(-1); InputTextWithHint("##filter","Search locations",search,sizeof search);
    BeginChild("locations",{0,std::max(95.f,GetContentRegionAvail().y-190)});
    for(int i=0;i<(int)sites.size();++i){
        auto& s=sites[i];
        if(s.island!=island||(!category.empty()&&category!=s.category)||(hideDone&&s.done())||!contains(s.name,search)) continue;
        PushID(i);
        auto label=std::string(s.done()?"[+] ":s.manual==0?"[-] ":"[?] ")+s.name;
        if(Selectable(label.c_str(),selected==i)) selected=i;
        if(IsItemHovered()) SetTooltip("%s / %s",s.category.c_str(),s.x<0?"Unmapped":"Mapped");
        PopID();
    }
    EndChild(); Separator();
    if(selected>=0){
        auto& s=sites[selected]; TextWrapped("%s",s.name.c_str());
        TextColored(gold,"%s  /  %s",s.manual<0?"Automatic":"Manual",s.done()?"Complete":s.manual==0?"Incomplete":"Unknown");
        if(Button("Complete")){s.manual=1;persist();} SameLine();
        if(Button("Incomplete")){s.manual=0;persist();} SameLine();
        if(Button("Reset")){s.manual=-1;persist();}
        TextWrapped("F8: place at cursor. F9 / F10: learn completed / open icon at this pin for this session.");
        bool positive=IsKeyPressed(ImGuiKey_F9,false);
        if(positive || IsKeyPressed(ImGuiKey_F10,false)){
            if(!lock||lock->island!=s.island||s.x<0||s.category=="exploration") notice="Select a mapped activity with a clear icon.";
            else {
                cv::Point p(cvRound(s.x*lock->scale+lock->dx),cvRound(s.y*lock->scale+lock->dy));
                notice=markers.teach(s.markerType,positive,frame,p)?(positive?"Completed sample saved in memory.":"Open sample saved in memory."):"No distinct icon visible.";
            }
        }
        if(IsKeyPressed(ImGuiKey_F8,false) && lock && lock->island==s.island && outside && mouse.x>=0 && mouse.x<size.x && mouse.y>=0 && mouse.y<size.y){
            double x=(mouse.x-lock->dx)/lock->scale,y=(mouse.y-lock->dy)/lock->scale;
            if(x>=0&&y>=0&&x<referenceSizes.at(s.island).width&&y<referenceSizes.at(s.island).height){ s.x=x; s.y=y; persist(); }
        }
    } else TextWrapped("Choose a location to review or correct its status.");
    TextColored(gold,"F4 / Ctrl+M: back    F5: move panel"); End();
}
