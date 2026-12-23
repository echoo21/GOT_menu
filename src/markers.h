#pragma once
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <map>
#include <string>

// Session-only, user-labelled samples. Require a positive and a counterexample.
struct Markers {
    struct Pair { cv::Mat complete, open; };
    std::map<std::string,Pair> types;
    std::map<std::string,int> streak;
    static cv::Mat patch(const cv::Mat& frame,cv::Point at,int radius){
        cv::Rect r(at.x-radius,at.y-radius,radius*2+1,radius*2+1);
        if((r & cv::Rect(0,0,frame.cols,frame.rows))!=r) return {};
        cv::Mat gray; cv::cvtColor(frame(r),gray,cv::COLOR_BGRA2GRAY); return gray;
    }
    bool teach(const std::string& type,bool done,const cv::Mat& frame,cv::Point at){
        auto sample=patch(frame,at,11);
        if(sample.empty()) return false;
        cv::Scalar mean,sd; cv::meanStdDev(sample,mean,sd);
        if(sd[0]<25) return false;
        auto& pair=types[type];
        (done?pair.complete:pair.open)=sample; streak.clear(); return true;
    }
    bool seen(const std::string& id,const std::string& type,const cv::Mat& frame,cv::Point at){
        auto it=types.find(type);
        if(it==types.end()||it->second.complete.empty()||it->second.open.empty()) return false;
        auto region=patch(frame,at,14);
        auto score=[&](const cv::Mat& sample){
            cv::Mat result; cv::matchTemplate(region,sample,result,cv::TM_CCOEFF_NORMED);
            double best; cv::minMaxLoc(result,nullptr,&best); return best;
        };
        int& n=streak[id];
        if(region.empty() || score(it->second.complete)<.96 || score(it->second.open)>.76) n=0;
        else if(n<3) ++n;
        return n==3;
    }
};
