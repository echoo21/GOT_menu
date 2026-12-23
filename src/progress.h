#pragma once
#include <filesystem>
#include <string>
#include <vector>

struct Site {
    std::string id, island, category, name, markerType;
    double x=-1, y=-1;
    int manual=-1; // -1 automatic, 0 incomplete, 1 complete
    bool observed=false;
    bool done() const { return manual<0 ? observed : manual==1; }
};
std::vector<Site> load(const std::filesystem::path& catalog, const std::filesystem::path& profile);
bool save(const std::filesystem::path& profile,const std::vector<Site>& sites);
