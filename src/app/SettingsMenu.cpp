#include "SettingsMenu.h"
#include "MenuGlyphs.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace {
using Box=glm::vec4;
using Text=std::u32string_view;
constexpr float width=432,height=690,inset=26,span=width-2*inset;
constexpr int hours[]={390,720,1050,1260};
constexpr unsigned ink=0xf5f7fa,muted=0xb3c2ce,faint=0x778693,accent=0xffc679,
                   dark=0x121c25,edge=0x35434f,control=0x24313d,over=0x334554;
struct Quad { Box rect,tint,region; float radius; };

std::u32string ascii(const std::string& s) {return {s.begin(),s.end()};}
glm::vec4 rgba(unsigned rgb,float alpha) {
    return {((rgb>>16)&255)/255.f,((rgb>>8)&255)/255.f,(rgb&255)/255.f,alpha};
}

// 一次实例化绘制整个界面，纯色块取图集最后一角的白色纹素。
struct Canvas {
    std::vector<Quad> quads;
    void box(Box r,unsigned rgb,float radius=0,float alpha=1,Box image={1016,2040,0,0}) {
        if(r.z<=0 || r.w<=0) return;
        quads.push_back({r,rgba(rgb,alpha),image/Box(1024,2048,1024,2048),radius});
    }
    void dot(float x,float y,float r,unsigned color,float a=1) {
        box({x-r,y-r,r*2,r*2},color,r,a);
    }
    // 图集使用 48 像素字身，64 像素字格。按实际字宽对齐英文、数字和汉字。
    void text(float x,float y,Text str,float px,unsigned color,float align=0) {
        const float k=px/48.f;
        auto glyph=[](char32_t c) {
            auto i=menuGlyphs.find(c);
            if(i==Text::npos) throw std::runtime_error("Missing glyph in the settings texture atlas");
            return int(i);
        };
        if(align!=0) for(auto c:str) x-=menuAdvances[glyph(c)]*k*align;
        for(auto c:str) {
            const int i=glyph(c);
            const float w=menuAdvances[i]*k;
            if(c!=U' ') box({x+w*.5f-32*k,y-32*k,64*k,64*k},color,0,1,{(i%16)*64.f,(i/16)*64.f,64,64});
            x+=w;
        }
    }
    void rule(float y) {box({inset,y,span,1},edge);}
};
}

SettingsMenu::SettingsMenu(const GpuAssets& gpu,bool hasGI):
    capable(hasGI),program(gpu.menuProgram),atlas(gpu.menuAtlas) {
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    glGenBuffers(1,&buffer);
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    const size_t offsets[]={offsetof(Quad,rect),offsetof(Quad,tint),offsetof(Quad,region),offsetof(Quad,radius)};
    for(int i=0;i<4;++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,i==3 ? 1 : 4,GL_FLOAT,GL_FALSE,sizeof(Quad),reinterpret_cast<void*>(offsets[i]));
        glVertexAttribDivisor(i,1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program,"atlas"),0);
    viewportLoc=glGetUniformLocation(program,"viewport");
    glUseProgram(0);
    layout();
}

SettingsMenu::~SettingsMenu() {
    glDeleteBuffers(1,&buffer);
    glDeleteVertexArrays(1,&vao);
}

void SettingsMenu::resize(int w,int h) {
    if(size.x==w && size.y==h) return;
    size={w,h};
    scale=std::min({std::max(1.f,h/900.f),h/(height+24.f),w/(width+24.f)});
    origin=glm::round(glm::vec2(std::max(12.f*scale,w-(width+28)*scale),.5f*(h-height*scale)));
    cancelPointer();
}

void SettingsMenu::layout() {
    items.clear();
    auto row=[&](Id id,float y,int count=1,bool enabled=true,float h=42) {
        float cell=span/count;
        for(int i=0;i<count;++i) items.push_back({id,i,{inset+i*cell,y,cell,h},enabled});
    };
    items.push_back({Id::Close,0,{width-100,14,80,44},true});
    row(Id::Tab,68,3);
    const bool gi=capable && settings.view!=GIView::Legacy;
    if(page==0) {
        row(Id::Time,238,1,true,46);
        row(Id::Preset,303,4);
        row(Id::Period,390,4);
        row(Id::Azimuth,473,1,true,36);
        row(Id::Elevation,539,1,true,36);
    } else if(page==1) {
        row(Id::Lighting,172,3,capable);
        row(Id::Channel,263,5,gi && settings.view!=GIView::NoBounce);
        row(Id::Lamps,356,3);
        row(Id::Panel,414,1,gi,72);
        row(Id::Material,535,3,gi);
    } else {
        row(Id::Bounces,174,4,gi && settings.view!=GIView::NoBounce);
        row(Id::Trace,241,1,gi,74);
        row(Id::History,315,1,gi,74);
        row(Id::Grass,389,1,true,74);
        row(Id::Clock,522,3);
    }
    items.push_back({Id::Reset,0,{inset,626,142,44},true});
    items.push_back({Id::Resume,0,{width-inset-184,626,184,44},true});
}

void SettingsMenu::toggle() {
    opened=!opened;
    cancelPointer();
    focused=-1;
    if(opened) layout();
}

void SettingsMenu::cancelPointer() {
    hovered=pressed=-1;
    mouse={-1,-1};
}

int SettingsMenu::hit() const {
    for(int i=0;i<int(items.size());++i) {
        const auto& r=items[i].rect;
        if(items[i].enabled && mouse.x>=r.x && mouse.x<r.x+r.z && mouse.y>=r.y && mouse.y<r.y+r.w) return i;
    }
    return -1;
}

void SettingsMenu::cursor(float x,float y) {
    if(!opened) return;
    mouse=(glm::vec2(x,y)-origin)/scale;
    hovered=hit();
    if(pressed>=0 && items[pressed].slider()) drag(items[pressed]);
}

void SettingsMenu::drag(const Item& item) {
    const auto& r=item.rect;
    const float t=std::clamp((mouse.x-r.x-8)/(r.z-16),0.f,1.f);
    const auto a=settings.angles();
    if(item.id==Id::Time) settings.seek(std::min(1439,int(std::round(t*1440))));
    if(item.id==Id::Azimuth) settings.aim(std::round(t*360-180),a.y);
    if(item.id==Id::Elevation) settings.aim(a.x,std::round(t*178-89));
}

void SettingsMenu::click(bool down) {
    if(!opened) return;
    focused=-1;
    if(down) {
        pressed=hit();
        if(pressed>=0 && items[pressed].slider()) drag(items[pressed]);
        return;
    }
    const int i=pressed;
    pressed=-1;
    if(i<0) return;
    if(items[i].slider()) drag(items[i]);
    else if(hit()==i) activate(items[i]);
}

void SettingsMenu::activate(Item item) {
    if(!item.enabled) return;
    const int i=item.index;
    switch(item.id) {
    case Id::Close: case Id::Resume: toggle(); return;
    case Id::Tab: page=i; break;
    case Id::Preset: settings.seek(hours[i]); break;
    case Id::Period: settings.period=i; break;
    case Id::Lighting: settings.view=i==0 ? GIView::Full : i==1 ? GIView::NoBounce : GIView::Legacy; break;
    case Id::Channel: settings.view=i==0 ? GIView::Full : GIView(i+1); break;
    case Id::Lamps: settings.lamps=CampusSettings::Lamps(i); break;
    case Id::Panel: settings.panel=!settings.panel; break;
    case Id::Material: settings.finish=CampusSettings::Finish(i); break;
    case Id::Bounces: settings.bounces=i+1; break;
    case Id::Trace: settings.screenTrace=!settings.screenTrace; break;
    case Id::History: settings.accumulate=!settings.accumulate; break;
    case Id::Grass: settings.grass=!settings.grass; break;
    case Id::Clock: settings.clock=CampusSettings::Clock(i); break;
    case Id::Reset: settings=CampusSettings{}; break;
    default: return;
    }
    layout();
    hovered=hit();
}

void SettingsMenu::navigate(int key,bool shift,bool repeat) {
    if(!opened || pressed>=0) return;
    const int direction=key==GLFW_KEY_LEFT ? -1 : key==GLFW_KEY_RIGHT ? 1 : 0;
    if(direction && focused>=0 && items[focused].slider()) {
        const auto a=settings.angles();
        auto id=items[focused].id;
        if(id==Id::Time) settings.seek(settings.minute()+direction*(shift ? 15 : 1));
        if(id==Id::Azimuth) settings.aim(a.x+direction,a.y);
        if(id==Id::Elevation) settings.aim(a.x,a.y+direction);
    } else if(key==GLFW_KEY_TAB || key==GLFW_KEY_UP || key==GLFW_KEY_DOWN || direction) {
        int step=(key==GLFW_KEY_TAB && shift) || key==GLFW_KEY_UP || direction<0 ? -1 : 1;
        const int n=int(items.size());
        if(focused<0) focused=step>0 ? 0 : 1;
        do {focused=(focused+step+n)%n;} while(!items[focused].enabled);
    } else if(!repeat && focused>=0 && (key==GLFW_KEY_ENTER || key==GLFW_KEY_SPACE)) {
        activate(items[focused]);
    }
}

void SettingsMenu::draw(bool showClock) const {
    if(!opened && !showClock) return;
    Canvas p;
    const auto clock=ascii(settings.timeText());
    if(!opened) {
        p.box({0,0,120,40},dark,12,.87f);
        p.text(14,20,clock,18,ink);
        p.text(106,20,settings.running ? U"运行中" : U"已暂停",13,accent,1);
    } else {
        const bool gi=capable && settings.view!=GIView::Legacy;
        const bool bounce=gi && settings.view!=GIView::NoBounce;
        const auto a=settings.angles();
        constexpr float right=width-inset;
        p.quads.reserve(220);
        for(int i=1;i<=12;++i) {
            float d=i*1.45f;
            p.box({-d,4-d,width+2*d,height+2*d},0x03080c,20+d,.033f);
        }
        p.box({-1,-1,width+2,height+2},0xdfedf7,21,.26f);
        p.box({0,0,width,height},dark,20,.983f);
        for(int i=0;i<3;i++) {
            float x=inset+(i%2 ? 17 : 7),y=29+8*i;
            p.box({inset,y-1,24,2},accent,1);
            p.dot(x,y,4.6f,dark);
            p.dot(x,y,3,accent);
        }
        p.text(64,36,U"漫游设置",23,ink);
        p.rule(109);
        p.rule(609);
        auto hint=[&](float y,Text title,Text detail) {
            p.text(inset,y,title,16,ink);
            p.text(right,y,detail,13,muted,1);
        };
        if(page==0) {
            const int m=settings.minute();
            int art=a.y<-5 ? 3 : a.y>18 ? 1 : m<720 ? 0 : 2;
            p.box({inset,128,span,104},0xffffff,12,1,{0,1024.f+art*212,760,208});
            p.text(45,163,clock,40,ink);
            p.text(45,205,settings.running ? U"返回后继续流逝" : U"时间已暂停",14,ink);
            for(int j=0;j<=4;++j) {
                constexpr Text marks[]={U"00",U"06",U"12",U"18",U"24"};
                p.text(inset+8+(span-16)*j/4,281,marks[j],13,muted,.5f);
            }
            hint(369,U"昼夜周期",U"现实中度过一天所需的时间");
            auto angle=[&](float y,Text label,Text keys,float value) {
                p.text(inset,y,label,16,ink);
                p.text(inset+84,y,keys,14,muted);
                p.text(right,y,ascii(std::to_string(int(std::round(value))))+U"°",17,accent,1);
            };
            angle(462,U"太阳方位",U"J / L",a.x);
            angle(528,U"太阳高度",U"I / K",a.y);
            p.text(inset,587,U"漫游时按 T 开始或暂停，选择时刻会重置太阳角度",14,muted);
        } else if(page==1) {
            hint(150,U"光照模式",capable ? U"实时预览" : U"OpenGL 3.3 仅支持兼容光照");
            hint(241,U"光照分量",bounce ? U"单独查看所选分量" : U"全局光照下可用");
            hint(334,U"校园路灯",U"自动模式会在黄昏增亮");
            p.rule(412);
            p.rule(488);
            hint(512,U"展品材质",gi ? U"同时作用于雕像和高达" : U"兼容光照下不可用");
        } else {
            hint(150,U"漫反射次数",bounce ? U"次数越高，计算量越大" : U"全局光照下可用");
            p.rule(238);
            p.rule(314);
            p.rule(388);
            p.rule(465);
            hint(499,U"时钟显示",U"自动模式在暂停两秒后隐藏时钟");
            p.text(inset,587,gi ? U"修改即时生效，恢复默认不会移动角色" : U"兼容光照下不使用光线追踪和时域降噪",13,muted);
        }
        for(int i=0;i<int(items.size());++i) {
            const auto& item=items[i];
            const auto id=item.id;
            const auto r=item.rect;
            const float x=r.x+r.z*.5f,y=r.y+r.w*.5f;
            const int j=item.index;
            const bool hover=i==hovered,down=i==pressed,active=item.enabled;
            const unsigned fill=down ? 0x465a6b : hover ? over : control;
            if(focused==i) {
                p.box({r.x-1,r.y-1,r.z+2,r.w+2},accent,9);
                p.box({r.x+1,r.y+1,r.z-2,r.w-2},dark,7);
            }
            auto segment=[&](const auto& labels,bool on) {
                p.box({r.x+3,r.y+3,r.z-6,r.w-6},!active ? 0x1d2832 : on ? (hover ? 0xffda9e : accent) : fill,7);
                p.text(x,y,labels[j],15,!active ? faint : on ? dark : ink,.5f);
            };
            auto toggleRow=[&](Text name,Text detail,bool on) {
                if(hover) p.box({r.x-6,r.y+4,r.z+12,r.w-8},fill,8);
                p.text(inset+2,y-11,name,16,active ? ink : faint);
                p.text(inset+2,y+13,detail,13,active ? muted : faint);
                p.box({right-49,y-12,47,24},!active ? control : on ? accent : 0x536777,12);
                p.dot(right-(on ? 14.f : 37.f),y,9,!active ? faint : on ? dark : ink);
            };
            switch(id) {
            case Id::Close:
                if(hover) p.box({r.x+3,r.y+4,r.z-6,r.w-8},fill,7);
                p.text(x-13,y,U"Esc",15,muted,.5f);
                p.text(x+18,y-1,U"×",24,ink,.5f);
                break;
            case Id::Tab: {
                constexpr Text tabs[]={U"时间与太阳",U"光照与材质",U"渲染设置"};
                if(hover) p.box({r.x+2,r.y+2,r.z-4,r.w-6},fill,6);
                p.text(x,y-2,tabs[j],16,page==j ? accent : ink,.5f);
                if(page==j) p.box({r.x+5,108,r.z-10,3},accent,1.5f);
                break;
            }
            case Id::Time: case Id::Azimuth: case Id::Elevation: {
                const float t=id==Id::Time ? settings.minute()/1440.f :
                              id==Id::Elevation ? (a.y+89)/178 : (a.x+180)/360;
                const float start=r.x+8,length=r.z-16,thumb=start+length*t;
                const float cy=id==Id::Time ? y-6 : y;
                if(id==Id::Time)
                    p.box({start,cy-4,length,8},0xffffff,4,1,{0,1880,760,16});
                else {
                    p.box({start,cy-2,length,4},0x506272,2);
                    p.box({start,cy-2,length*t,4},accent,2);
                }
                if(hover || down) p.dot(thumb,cy,14,accent,.22f);
                p.dot(thumb,cy,9,dark);
                p.dot(thumb,cy,7.5f,down ? accent : ink);
                p.dot(thumb,cy,3,dark);
                break;
            }
            case Id::Preset: {
                constexpr Text labels[]={U"清晨",U"正午",U"黄昏",U"夜间"};
                segment(labels,settings.minute()==hours[j]);
                break;
            }
            case Id::Period: {
                constexpr Text labels[]={U"1 分钟",U"3 分钟",U"6 分钟",U"12 分钟"};
                segment(labels,settings.period==j);
                break;
            }
            case Id::Lighting: {
                constexpr Text labels[]={U"全局光照",U"关闭反弹",U"兼容光照"};
                segment(labels,j==(!gi ? 2 : bounce ? 0 : 1));
                break;
            }
            case Id::Channel: {
                constexpr Text labels[]={U"合成",U"漫反射",U"光泽",U"环境光",U"直接光"};
                segment(labels,settings.view==(j==0 ? GIView::Full : GIView(j+1)));
                break;
            }
            case Id::Lamps: {
                constexpr Text labels[]={U"自动",U"常亮",U"关闭"};
                segment(labels,int(settings.lamps)==j);
                break;
            }
            case Id::Panel:
                toggleRow(U"矩形补光灯",U"从相机左上方照亮近处的物体",settings.panel && gi);
                break;
            case Id::Material: {
                constexpr Text labels[]={U"原始材质",U"冷色基色",U"低粗糙度"};
                segment(labels,int(settings.finish)==j);
                break;
            }
            case Id::Bounces: {
                constexpr Text labels[]={U"1 次",U"2 次",U"3 次",U"4 次"};
                segment(labels,settings.bounces==j+1);
                break;
            }
            case Id::Trace:
                toggleRow(U"屏幕空间追踪",U"先查屏幕深度，未命中时追踪场景",settings.screenTrace && gi);
                break;
            case Id::History:
                toggleRow(U"时域降噪",U"复用前几帧的光照，减少画面噪点",settings.accumulate && gi);
                break;
            case Id::Grass:
                toggleRow(U"近景草叶",U"显示草坪上随风摆动的草叶",settings.grass);
                break;
            case Id::Clock: {
                constexpr Text labels[]={U"自动",U"常显",U"隐藏"};
                segment(labels,int(settings.clock)==j);
                break;
            }
            case Id::Reset: case Id::Resume: {
                const bool resume=id==Id::Resume;
                p.box({r.x+2,r.y+2,r.z-4,r.w-4},resume ? (hover ? 0xffda9e : accent) : fill,9);
                p.text(x,y,resume ? U"返回场景" : U"恢复默认",16,resume ? dark : ink,.5f);
                break;
            }
            }
        }
    }
    glUseProgram(program);
    const glm::vec2 anchor=opened ? origin : glm::vec2(18*scale);
    glUniform4f(viewportLoc,anchor.x/scale,anchor.y/scale,scale/size.x,scale/size.y);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,atlas);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBufferData(GL_ARRAY_BUFFER,p.quads.size()*sizeof(Quad),p.quads.data(),GL_STREAM_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,GLsizei(p.quads.size()));
    glDisable(GL_BLEND);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D,0);
    glUseProgram(0);
}
