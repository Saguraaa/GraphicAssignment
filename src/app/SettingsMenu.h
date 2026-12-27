#pragma once
#include "CampusSettings.h"

// 所有点击区域和绘制位置共用同一套面板坐标。窗口与帧缓冲的比例由 GLFW 层转换。
class SettingsMenu {
public:
    CampusSettings settings;
    explicit SettingsMenu(const GpuAssets& gpu,bool hasGI);
    ~SettingsMenu();
    SettingsMenu(const SettingsMenu&)=delete;
    SettingsMenu& operator=(const SettingsMenu&)=delete;
    bool visible() const { return opened; }
    bool pointing() const { return hovered>=0 || pressed>=0; }
    void resize(int width,int height);
    void toggle();
    void cancelPointer();
    void cursor(float x,float y);
    void click(bool down);
    void navigate(int key,bool shift,bool repeat);
    void draw(bool showClock) const;

private:
    enum class Id { Close,Tab,Time,Preset,Period,Azimuth,Elevation,Lighting,Channel,Lamps,
                    Panel,Material,Bounces,Trace,History,Grass,Clock,Reset,Resume };
    struct Item {
        Id id;
        int index;
        glm::vec4 rect;
        bool enabled;
        bool slider() const {return id==Id::Time || id==Id::Azimuth || id==Id::Elevation;}
    };
    bool opened=false,capable;
    int page=0,hovered=-1,pressed=-1,focused=-1;
    float scale=1.f;
    glm::vec2 size{0},origin{0},mouse{-1};
    std::vector<Item> items;
    GLuint program=0,atlas=0,vao=0,buffer=0;
    GLint viewportLoc=-1;
    void layout();
    int hit() const;
    void drag(const Item& item);
    void activate(Item item);
};
