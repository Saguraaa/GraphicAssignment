#include "CampusSettings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
float wrapAngle(float a) {
    if(a>180.f || a<-180.f) a=std::remainder(a,360.f);
    return a;
}
}

int CampusSettings::minute() const {
    return int(std::floor(hour*60.+1.e-8))%1440;
}

std::string CampusSettings::timeText() const {
    const int m=minute();
    char s[8];
    std::snprintf(s,sizeof(s),"%02d:%02d",m/60,m%60);
    return s;
}

void CampusSettings::seek(int m) {
    hour=((m%1440+1440)%1440)/60.;
    adjustment={0,0};
    sinceAim=0;
}

void CampusSettings::advance(double seconds) {
    if(!running || seconds<=0.) return;
    const double delta=seconds*24./(60.*periods[period]);
    hour=std::fmod(hour+delta,24.);
    sinceAim=std::min(2.,sinceAim+delta);
}

glm::vec2 CampusSettings::orbit() const {
    // 06:00 日出、18:00 日落，09:00 精确保留原场景的方位和高度。
    constexpr double quarter=0.7853981633974483;
    const DirectionalLight start;
    return {start.azimuth+float((hour-9.)*15.),
            float(start.elevation*std::sin((hour-6.)*quarter/3.)/std::sin(quarter))};
}

glm::vec2 CampusSettings::angles() const {
    // 手调后暂停时保持角度。继续流逝时平滑接回日轨，避免瞬移或永久白昼。
    const float t=glm::smoothstep(0.f,2.f,float(sinceAim));
    auto a=orbit()+glm::vec2(sinceAim==0 ? adjustment.x : wrapAngle(adjustment.x),adjustment.y)*(1.f-t);
    return {wrapAngle(a.x),std::clamp(a.y,-89.f,89.f)};
}

void CampusSettings::aim(float azimuth,float elevation) {
    const auto a=orbit();
    // 暂停时保留滑块的端点符号，恢复计时后再沿最短弧回到日轨。
    adjustment={wrapAngle(azimuth)-a.x,std::clamp(elevation,-89.f,89.f)-a.y};
    sinceAim=0;
}

void CampusSettings::apply(RenderSettings& s,const Frame& frame,bool hasGI) const {
    const auto a=angles();
    const float h=a.y;
    s.sun.azimuth=a.x;
    s.sun.elevation=h;
    s.sun.intensity*=glm::smoothstep(0.f,17.f,h);
    s.sun.twilight=glm::smoothstep(-9.f,1.f,h)*(1.f-glm::smoothstep(1.f,23.f,h));
    // 仅在最终显示时提高暗部可读性。线性测量和单项分量保持原始能量。
    s.shadowLift=std::exp2(3.3f*(1.f-glm::smoothstep(-9.f,30.f,h)))-1.f;
    s.gi.environment=glm::mix(.045f,1.f,glm::smoothstep(-9.f,22.f,h));
    s.gi.lampPower=lamps==Lamps::Off ? 0.f : lamps==Lamps::On ? 5.f :
                   glm::mix(5.f,1.f,glm::smoothstep(-4.f,6.f,h));
    s.grassBlades=grass;
    s.gi.view=hasGI ? view : GIView::Legacy;
    if(s.gi.view==GIView::Legacy) return;
    s.gi.bounces=bounces;
    s.gi.accumulate=accumulate;
    s.gi.screenTrace=screenTrace;
    if(panel) setAreaLight(s,frame);
    if(finish==Finish::Cool) s.gi.splatMaterial={.12f,1.1f,2.f,-1};
    if(finish==Finish::Smooth) s.gi.splatMaterial={1,1,1,.12f};
}
