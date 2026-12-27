#include "CampusControls.h"
#include <algorithm>

CampusControls::CampusControls(const Scene& scene,const GpuAssets& assets,bool hasGI):
    scene(scene),walk(scene),menu(assets,hasGI),hasGI(hasGI) {}

void CampusControls::resetPointer() {
    haveCursor=false;
    menu.cancelPointer();
}

void CampusControls::key(int key,int action,int modifiers) {
    if(action==GLFW_RELEASE) return;
    if(key==GLFW_KEY_ESCAPE) {
        if(action==GLFW_PRESS) {
            menu.toggle();
            // 菜单与漫游的光标坐标系不同。切换后首个事件只记录位置，避免镜头跳转。
            haveCursor=false;
        }
        return;
    }
    if(paused()) {
        menu.navigate(key,(modifiers&GLFW_MOD_SHIFT)!=0,action==GLFW_REPEAT);
        return;
    }
    // 漫游中的开关只响应首次按下，菜单里的方向键仍允许连续微调。
    if(action!=GLFW_PRESS) return;
    switch(key) {
    case GLFW_KEY_SPACE: walk.jump(); break;
    case GLFW_KEY_F: walk.interact(scene); break;
    case GLFW_KEY_V: walk.switchView(scene); break;
    case GLFW_KEY_T:
        menu.settings.running=!menu.settings.running;
        clockNotice=2.;
        break;
    }
}

void CampusControls::cursor(double x,double y) {
    if(paused()) { menu.cursor(float(x),float(y)); return; }
    if(haveCursor) walk.look(scene,float(x-lastCursor.x),float(y-lastCursor.y));
    haveCursor=true;
    lastCursor={x,y};
}

void CampusControls::click(bool down) {
    if(paused()) menu.click(down);
}

void CampusControls::update(double dt,float right,float forward,bool crouch,float azimuth,float altitude) {
    if(paused()) return;
    const float step=float(std::clamp(dt,0.,.05));
    walk.move(right,forward,step,crouch);
    wind+=dt;
    clockNotice=std::max(0.,clockNotice-dt);
    auto& s=menu.settings;
    // 先推进日轨，再把连续的方位和高度输入作用到该时刻的太阳上。
    s.advance(dt);
    if(azimuth || altitude) {
        const auto a=s.angles();
        s.aim(a.x+60.f*step*azimuth,a.y+35.f*step*altitude);
    }
}

Frame CampusControls::frame(int w,int h,RenderSettings& state) const {
    const auto result=walk.frame(scene,w,h,state);
    state.windTime=float(wind);
    state.prompt=state.prompt && !paused();
    menu.settings.apply(state,result,hasGI);
    state.gi.dayCycle=menu.settings.running && !paused();
    return result;
}

void CampusControls::drawOverlay() const {
    const auto& s=menu.settings;
    menu.draw(s.clock==CampusSettings::Clock::Always ||
              (s.clock==CampusSettings::Clock::Auto && (s.running || clockNotice>0.)));
}
