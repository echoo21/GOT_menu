#include "overlay.h"
#include <iostream>
#include <fstream>
int main(int argc,char** argv){
    int w=1920,h=1080,x=100,y=5,a=90,b=72;
    cv::Mat base(h,w,CV_8UC4);
    if(argc==2){
        std::ifstream file(argv[1],std::ios::binary);
        int f[6]; if(!file.read((char*)f,sizeof f))return 2;
        if(f[0]!=w||f[1]!=h)return 3;
        x=f[2]; y=f[3]; a=f[4]; b=f[5];
        if(!file.read((char*)base.data,base.total()*4))return 4;
    } else {
        cv::RNG rng(73);
        cv::Mat terrain(180,320,CV_8UC1); rng.fill(terrain,cv::RNG::UNIFORM,0,255);
        cv::resize(terrain,terrain,base.size(),0,0,cv::INTER_CUBIC);
        cv::cvtColor(terrain,base,cv::COLOR_GRAY2BGRA);
        cv::rectangle(base,{x,y,a,b},cv::Scalar::all(240),cv::FILLED);
        cv::putText(base,"MAP",{x+6,y+50},cv::FONT_HERSHEY_SIMPLEX,1.2,cv::Scalar::all(10),3);
    }
    Overlay app; app.registration.add("Tsushima",base,{x,y,a,b}); app.referenceSizes["Tsushima"]=base.size();
    int failures=0;
    for(auto size:{cv::Size(1280,720),cv::Size(1600,900),cv::Size(2560,1440),cv::Size(1920,1200),cv::Size(2560,1080)}){
        cv::Mat test(size,CV_8UC4,cv::Scalar::all(0));
        double ratio=std::min(double(size.width)/w,double(size.height)/h);
        int dx=(size.width-cvRound(w*ratio))/2,dy=(size.height-cvRound(h*ratio))/2;
        cv::Rect roi(dx,dy,size.width-2*dx,size.height-2*dy);
        cv::resize(base,test(roi),roi.size());
        auto pose=app.locateClient(test);
        double err=pose?std::hypot(pose->dx-dx,pose->dy-dy)+std::abs(pose->scale-ratio)*std::hypot(w,h):-1;
        std::cout<<size<<" projection error bound: "<<err<<" px\n";
        if(err<0 || err>5) failures++;
    }
    return failures;
}
