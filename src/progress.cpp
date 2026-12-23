#include "progress.h"
#include <windows.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <map>
#include <cmath>

std::vector<Site> load(const std::filesystem::path& catalog, const std::filesystem::path& profile) {
    std::ifstream csv(catalog);
    std::string line;
    std::getline(csv,line);
    std::vector<Site> sites;
    std::map<std::string,size_t> ids;
    while(std::getline(csv,line)) {
        if(line.empty()) continue;
        std::istringstream row(line);
        Site s;
        std::string x,y,source;
        for(auto p:{&s.id,&s.island,&s.category,&s.name,&x,&y,&source})
            if(!std::getline(row,*p,',')) throw std::runtime_error("Invalid catalog row: "+line);
        if(s.id.empty() || s.name.empty() || s.category.empty() || source.empty() ||
           (s.island!="Tsushima" && s.island!="Iki") || !ids.emplace(s.id,sites.size()).second)
            throw std::runtime_error("Invalid or duplicate site: "+s.id);
        if(!x.empty() || !y.empty()) {
            s.x=std::stod(x); s.y=std::stod(y);
            if(!std::isfinite(s.x+s.y)||s.x<0||s.y<0) throw std::runtime_error("Invalid coordinates");
        }
        if(s.category=="collectibles") {
            for(auto type:{"Fox Den","Singing Cricket","Sashimono Banner","Mongol Artifact","Record","Hot Spring","Bamboo Strike","Haiku","Lighthouse","Shrine"}){
                if(s.name.find(type)!=std::string::npos){ s.category=type; break; }
            }
        }
        s.markerType=s.island+":"+s.category+":"+source;
        sites.push_back(s);
    }
    if(sites.empty()) throw std::runtime_error("Missing or empty data/locations.csv");
    std::ifstream in(profile);
    if(!in && std::filesystem::exists(profile)) throw std::runtime_error("Cannot read progress file");
    while(std::getline(in,line)) {
        std::istringstream row(line);
        std::string id; int manual; bool observed; double x,y;
        if(!(row>>id>>manual>>observed>>x>>y) || manual < -1 || manual>1 || !std::isfinite(x+y))
            throw std::runtime_error("Invalid progress file; restore a backup before continuing.");
        if(ids.contains(id)) {
            auto& s=sites[ids.at(id)];
            s.manual=manual; s.observed=observed;
            if(x>=0 && y>=0){ s.x=x; s.y=y; }
        }
    }
    return sites;
}

bool save(const std::filesystem::path& profile,const std::vector<Site>& sites) {
    auto tmp=profile; tmp+=".tmp";
    std::ofstream out(tmp);
    out<<std::setprecision(16);
    for(const auto& s:sites) out<<s.id<<' '<<s.manual<<' '<<s.observed<<' '<<s.x<<' '<<s.y<<'\n';
    out.close();
    return out && MoveFileExW(tmp.c_str(),profile.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
