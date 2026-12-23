#include "markers.h"
int main(){
    Markers m;
    cv::Mat frame(100,100,CV_8UC4,cv::Scalar::all(0));
    cv::Point a(22,22),b(75,75);
    cv::circle(frame,a,8,cv::Scalar::all(245),-1);
    cv::circle(frame,b,8,cv::Scalar::all(245),2);
    if(!m.teach("shrine",true,frame,a)||!m.teach("shrine",false,frame,b)) return 1;
    for(int i=0;i<4;i++) if(m.seen("id","shrine",frame,b)||m.seen("id","fort",frame,a)) return 2;
    for(int i=0;i<2;i++) if(m.seen("id","shrine",frame,a)) return 3;
    if(m.seen("id","shrine",frame,{0,0})) return 4;
    for(int i=0;i<3;i++) if(m.seen("id","shrine",frame,a)!=(i==2)) return 5;
}
