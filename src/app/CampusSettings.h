#pragma once
#include "scene/Scene.h"

// 只保存漫游者可以改变的选项。相机、角色和检视变换由 Walkthrough 单独持有。
struct CampusSettings {
    enum class Lamps { Auto, On, Off };
    enum class Finish { Original, Cool, Smooth };
    enum class Clock { Auto, Always, Hidden };
    static constexpr int periods[]={1,3,6,12}; // 现实分钟 / 校园日
    bool running=false;
    int period=1;
    Lamps lamps=Lamps::Auto;
    Finish finish=Finish::Original;
    Clock clock=Clock::Auto;
    GIView view=GIView::Full;
    bool panel=false,accumulate=true,screenTrace=true,grass=true;
    int bounces=2;

    int minute() const;
    std::string timeText() const;
    void seek(int minute);
    void advance(double seconds);
    glm::vec2 angles() const;
    void aim(float azimuth,float elevation);
    void apply(RenderSettings& settings,const Frame& frame,bool hasGI) const;
private:
    double hour=9.;
    glm::vec2 adjustment{0};
    double sinceAim=0;
    glm::vec2 orbit() const;
};
