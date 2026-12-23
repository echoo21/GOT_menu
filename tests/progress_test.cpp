#include "progress.h"
#include <iostream>
int main(int argc,char** argv){
    if(argc!=2) return 1;
    auto path=std::filesystem::path("test-progress.txt");
    if(std::filesystem::exists(path)) return 2;
    auto sites=load(argv[1],path);
    auto& s=sites.front();
    if(s.done()) return 3;
    s.observed=true; s.manual=0; s.x=37; s.y=82;
    if(s.done() || !save(path,sites)) return 4;
    auto copy=load(argv[1],path);
    auto& c=copy.front();
    if(c.done() || !c.observed || c.x!=37 || c.y!=82) return 5;
    c.manual=-1;
    if(!c.done() || !save(path,copy)) return 6;
    std::filesystem::remove(path);
    std::cout<<copy.size()<<" catalog entries\n";
}
