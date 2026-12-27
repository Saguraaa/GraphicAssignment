#pragma once
#include "SettingsMenu.h"
#include "scene/Walkthrough.h"

class CampusControls {
    const Scene& scene;
    Walkthrough walk;
    SettingsMenu menu;
    bool hasGI;
    bool haveCursor=false;
    glm::dvec2 lastCursor{0};
    double wind=0,clockNotice=0;
public:
    CampusControls(const Scene& scene,const GpuAssets& assets,bool hasGI);
    bool paused() const { return menu.visible(); }
    bool pointing() const { return menu.pointing(); }
    void resetPointer();
    void key(int key,int action,int modifiers=0);
    void resize(int w,int h) { menu.resize(w,h); }
    void cursor(double x,double y);
    void click(bool down);
    void update(double dt,float right,float forward,bool crouch,float azimuth,float altitude);
    Frame frame(int w,int h,RenderSettings& state) const;
    void drawOverlay() const;
};
