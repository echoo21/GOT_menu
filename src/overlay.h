#pragma once
#include "progress.h"
#include "markers.h"
#include "registration.h"
#include <set>
#include <optional>
struct Overlay {
    std::vector<Site> sites;
    std::filesystem::path dir;
    Registration registration;
    std::map<std::string,cv::Size> referenceSizes;
    std::optional<Match> locateClient(const cv::Mat& image);
    Markers markers;
    cv::Mat frame;
    std::optional<Match> previous,lock;
    std::set<std::string> calibrated;
    std::string island="Tsushima",category,status,notice;
    std::optional<cv::Point> corner;
    bool menu=false,hideDone=false,quit=false,right=false;
    int selected=-1;
    char search[96]={};
    void init();
    void update(const cv::Mat& image);
    void reset();
    void draw();
    void persist();
};
