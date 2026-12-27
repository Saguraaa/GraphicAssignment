#include "GltfLoader.h"
#include <cmath>

namespace {
using V = glm::vec3;
const V X(1,0,0), Y(0,1,0), Z(0,0,1);

// 基色使用线性 RGB。下方均为练习场景的近似尺寸，单位为米。
enum class Finish { Flat, Steel, Copper, Glass, Stone };
struct Material {
    V color;
    float roughness = 0.78f, metallic = 0, finish=0;
    Finish slot=Finish::Flat;
};
const Material limestone{{.80f,.78f,.72f},1,1,0,Finish::Steel};
const Material concrete{{1,1,1},1,1,0,Finish::Stone};
const Material metal{{.24f,.27f,.30f},1,1,0,Finish::Steel};
const Material bronze{{.78f,.68f,.60f},1,1,0,Finish::Copper};
const Material glazing{{.88f,1.16f,1.38f},1,1,4,Finish::Glass};
const Material textured{{1,1,1},1,1};

// 每个面由两个逆时针三角形构成。所有网格都使用物体局部坐标。
void face(TriMesh& mesh, V p, V u, V v, Material m) {
    const V n = glm::normalize(glm::cross(u,v));
    for (V q : {p, p+u, p+u+v, p, p+u+v, p+v})
        mesh.vertices.push_back({q,n,m.color,m.roughness,m.metallic,m.finish});
}

void box(TriMesh& mesh, V center, V size, Material m) {
    const V a=X*size.x, b=Y*size.y, c=Z*size.z;
    const V p=center-(a+b+c)*0.5f;
    face(mesh,p+c,a,b,m); face(mesh,p,b,a,m);
    face(mesh,p+a,b,c,m); face(mesh,p,c,b,m);
    face(mesh,p+b,c,a,m); face(mesh,p,a,c,m);
}

// 一个材质合并为一个部件。法线贴图的 V 轴沿图片向下，竖墙上对应 -Y。
void addSurface(Model& model,const char* name,TriMesh mesh) {
    mesh.hasUV=true;
    model.parts.push_back({std::move(mesh),int(model.materials.size())});
    model.materials.emplace_back().name=name;
}

// 由局部米制坐标生成 UV，相邻路段共享同一个铺贴原点。长条收边可旋转 90 度。
void pave(TriMesh& mesh,float x0,float z0,float x1,float z1,float repeat,
          bool across=false,float height=0) {
    const auto first=mesh.vertices.size();
    face(mesh,{x0,height,z0},(z1-z0)*Z,(x1-x0)*X,textured);
    const V u=across ? -Z : X, v=across ? X : Z;
    for(auto i=first;i<mesh.vertices.size();++i) {
        auto& vert=mesh.vertices[i];
        vert.uv=glm::vec2(glm::dot(vert.position,u),glm::dot(vert.position,v))/repeat;
        vert.tangent=glm::vec4(u,-1);
    }
}

} // namespace

Model Model::ground() {
    TriMesh mesh,square,slate,ashlar;
    face(mesh,{-200,-0.035f,-200},400.f*Z,400.f*X,{{0.12f,0.19f,0.068f},0.98f});
    // 方石每图 4×4 块，中心铺装 40×20 块。沿四边用 40 cm 宽的条石收口。
    pave(square,-5.6f,-2.8f,5.6f,2.8f,1.12f);
    pave(slate,-6,-3.2f,6,-2.8f,.8f,true);
    pave(slate,-6,2.8f,6,3.2f,.8f,true);
    pave(slate,-6,-2.8f,-5.6f,2.8f,.8f);
    pave(slate,5.6f,-2.8f,6,2.8f,.8f);

    // 南侧入口、东西步道和楼前环路。砖缝来自贴图，各段共面且边界相接。
    auto path=[&](float x0,float z0,float x1,float z1) {
        pave(ashlar,x0,z0,x1,z1,1.6f);
    };
    path(-2,3.2f,2,9.6f);
    pave(slate,-2.4f,3.2f,-2,9.6f,.8f);
    pave(slate,2,3.2f,2.4f,9.6f,.8f);
    path(-12,-1.6f,-6,1.6f);
    path(6,-1.6f,12,1.6f);
    path(-23,-17,21,-9.6f);
    path(-23,9.6f,21,14);
    path(-23,14,-7.6f,30);
    path(7.6f,14,21,30);
    path(-7.6f,29.2f,7.6f,30);
    path(-24,30,22,34);
    path(-24,-17,-23,30);
    path(21,-17,22,30);
    path(-23,-9.6f,-12,9.6f);
    path(12,-9.6f,21,9.6f);

    Model model;
    model.parts.push_back({std::move(mesh)});
    addSurface(model,"Square",std::move(square));
    addSurface(model,"Border",std::move(slate));
    addSurface(model,"Walkway",std::move(ashlar));
    return model;
}

namespace {
// 同一楼层按材质合批，竖墙 V 向下，水平面按米铺贴。使用纹理目录作为槽名。
struct Architecture {
    Model model;
    TriMesh solid,steel,copper,glass,stone;
    int paneIndex=0;
    void draw(V p,V size,Material m,bool sideOnly=false) {
        if(m.finish==6) model.lamps.push_back({p,size*.5f,sideOnly});
        if(m.slot==Finish::Glass) {
            // Facade023A 一行有 16 个窄窗格，一栋楼高 8 行。按窗洞截取一格或一对，
            // 让原图中的百叶、玻璃和室内层次停在真正的窗框内。
            const int cells=std::max(size.x,size.z)>2.1f ? 2 : 1;
            const int start=(paneIndex*5)%(17-cells), row=(paneIndex*3+paneIndex/5)%8;
            ++paneIndex;
            const auto first=glass.vertices.size();
            box(glass,p,size,m);
            for(size_t i=first;i<glass.vertices.size();++i) {
                auto& vert=glass.vertices[i];
                const auto n=vert.normal;
                const auto u=n.y==0 ? glm::cross(Y,n) : X, v=n.y==0 ? -Y : Z;
                const V d=(vert.position-p)/size;
                const glm::vec2 st=glm::vec2(glm::dot(d,u),glm::dot(d,v))+.5f;
                vert.uv={(start+.05f+(cells-.1f)*st.x)/16.f,(row+.06f+.88f*st.y)/8.f};
                vert.tangent=glm::vec4(u,n.y<0 ? 1.f : -1.f);
            }
            return;
        }
        auto& dst=m.slot==Finish::Copper ? copper : m.slot==Finish::Steel ? steel :
                  m.slot==Finish::Stone ? stone : solid;
        box(dst,p,size,m);
    }
    void tiled(const char* name,TriMesh mesh,float repeat) {
        for(auto& vert:mesh.vertices) {
            const auto n=vert.normal;
            const auto u=std::abs(n.y)<.9999f ? glm::normalize(glm::cross(Y,n)) : X;
            const auto v=glm::cross(n,u)*(n.y<0 && std::abs(n.y)>.9999f ? 1.f : -1.f);
            vert.uv=glm::vec2(glm::dot(vert.position,u),glm::dot(vert.position,v))/repeat;
            vert.tangent=glm::vec4(u,n.y<-.9999f ? 1.f : -1.f);
        }
        addSurface(model,name,std::move(mesh));
    }
    Model finish() {
        if(!glass.vertices.empty()) addSurface(model,"Glass_Facade",std::move(glass));
        if(!steel.vertices.empty()) tiled("Frame_Steel",std::move(steel),1.2f);
        if(!copper.vertices.empty()) tiled("Trim_Copper",std::move(copper),.82f);
        if(!stone.vertices.empty()) tiled("Wall_Speckle",std::move(stone),1.5f);
        if(!solid.vertices.empty()) model.parts.push_back({std::move(solid)});
        return std::move(model);
    }
};
}

Model Model::plinth() {
    Architecture a;
    a.draw({0,.040f,0},{4.82f,.09f,1.60f},metal);
    a.draw({0,.168f,0},{5.02f,.166f,1.80f},concrete);
    a.draw({0,.260f,0},{5.04f,.018f,1.82f},metal);
    TriMesh top;
    box(top,{0,.2945f,0},{5.10f,.051f,1.90f},textured);
    a.tiled("Wall_Stone",std::move(top),2.4f);
    return a.finish();
}

Model Model::planter() {
    Architecture a;
    TriMesh turf;
    a.draw({0,.07f,0},{1.56f,.15f,1.56f},concrete);
    pave(turf,-.685f,-.685f,.685f,.685f,1.35f,false,.15f);
    a.tiled("Grass_Land",std::move(turf),1.35f);
    return a.finish();
}

Model Model::exhibitionPad() {
    Model model;
    TriMesh inner,edge;
    pave(inner,-7,-7,7,7,1.12f);
    for(float s:{-7.6f,7.f}) {
        pave(edge,-7.6f,s,7.6f,s+.6f,.8f,true);
        pave(edge,s,-7,s+.6f,7,.8f);
    }
    addSurface(model,"Floor_Square",std::move(inner));
    addSurface(model,"Floor_Slate",std::move(edge));
    return model;
}

Model Model::pillarBase() {
    Architecture a;
    a.draw({0,.11f,0},{.63f,.22f,.67f},metal);
    return a.finish();
}

// 面向局部 +Z，首层高 4.50 米，标准层高 3.60 米。楼板、外遮阳和窗框独立于墙皮。
Model Model::storeyDetails(Building kind,int bays,int level) {
    Architecture a;
    const bool base=level==0, art=kind==Building::Zhiyi, cafe=kind==Building::Canteen;
    const float w=3.f*bays, half=w*.5f, h=base ? 4.50f : 3.60f;
    // 墙、楼板和柱廊地面由 Blender 层型提供。这里按开间安装门窗、灯具与金属件。
    if(base) {
        // 入口深色顶棚、细框门和廊下灯带。
        a.draw({0,3.35f,1.1f},{6.45f,.14f,2.26f},metal);
        a.draw({0,3.27f,2.18f},{6.28f,.035f,.06f},bronze);
        for(int i=0;i<bays;++i)
            a.draw({3.f*i-half+1.5f,3.8975f,1.92f},{.25f,.045f,.25f},{{1,.92f,.75f},.48f,0,6});
    }
    for(int i=0;i<bays;++i) {
        const float x=(i+.5f)*3-half;
        const bool entry=base && (i==bays/2 || i==bays/2-1);
        bool blank=art && (level==2 || (level==1 && i%4!=1));
        if(blank) {
            a.draw({x,i%2 ? 2.16f : 1.36f,.042f},{1.02f,.36f,.09f},glazing);
            continue;
        }
        const float low=entry ? .05f : base ? (cafe ? .35f : 1.03f) : .68f;
        const float high=h-(base ? 1.01f : .65f);
        const float mid=(low+high)*.5f,breadth=entry ? 2.98f : (base ? 2.77f : 2.56f);
        const Material trim=(entry || cafe) ? bronze : metal;
        a.draw({x,mid,.035f},{breadth,high-low,.09f},trim);
        auto pane=glazing;
        pane.color*=.82f+.08f*((i+level*3)%5);
        a.draw({x,mid,.089f},{breadth-.11f,high-low-.09f,.034f},pane);
        for(int bar=-1;bar<=1;++bar)
            a.draw({x+bar*breadth*.25f,mid,.12f},{.042f,high-low,.06f},trim);
        a.draw({x,high-.59f,.12f},{breadth,.054f,.06f},trim);
        if(entry) {
            for(float side:{-.12f,.12f}) a.draw({x+side,1.16f,.17f},{.038f,.74f,.09f},limestone);
        } else {
            a.draw({x,low,.16f},{breadth+.09f,.09f,.36f},metal);
        }
        // 背立面窗带与采光端窗。
        a.draw({x,mid,-10.024f},{2.26f,high-low,.055f},pane);
        a.draw({x,mid,-10.06f},{.06f,high-low,.05f},metal);
        if(!base && !art && !cafe && (i==3 || i==8)) {
            // 致理楼竖向核心筒穿过水平窗带。
            a.draw({x,1.80f,.67f},{2.46f,3.60f,1.38f},metal);
            a.draw({x,1.78f,1.38f},{2.32f,3.48f,.065f},glazing);
            for(int j=-2;j<=2;++j) a.draw({x+j*.49f,1.8f,1.52f},{.067f,3.60f,.29f},bronze);
        }
        if(!base && !cafe && !art) {
            if(i%4==2) a.draw({x-1.32f,1.52f,.66f},{.18f,3.04f,.84f},bronze);
        }
        if(cafe && !base) for(int j=0;j<6;++j)
            a.draw({x-1.3f+.5f*j,1.52f,.42f},{.088f,3.04f,.66f},bronze);
    }
    for(float side:{-1.f,1.f}) for(int i=0;i<3;++i) {
        a.draw({side*(half+.026f),1.84f,-1.7f-3.2f*i},{.07f,1.88f,2.25f},glazing);
        a.draw({side*(half+.074f),1.84f,-1.7f-3.2f*i},{.045f,1.88f,.06f},metal);
    }
    if(art && level==2) {
        for(float side:{-1.f,1.f}) {
            a.draw({0,4.62f,-5+side*5.f},{6.f,.07f,.06f},metal);
            for(int j=-11;j<=11;++j)
                a.draw({.25f*j,4.11f,-5+side*5.f},{.04f,1.02f,.04f},metal);
        }
    }
    return a.finish();
}

// 致艺楼塔楼窗扇与敞厅护栏，开口对应 Blender 各层型。
// phase=0 标准层，1 下层敞厅，2 上层敞厅。
Model Model::towerDetails(int opening,int phase) {
    Architecture a;
    constexpr float span=3.f,half=7.5f;
    for(int i=0;i<5;++i) {
        const float x=span*(i-2);
        if(phase && i==opening) {
            if(phase==1) {
                for(float z:{-.15f,-9.85f}) {
                    a.draw({x,1.26f,z},{span,.055f,.055f},metal);
                    for(int j=-5;j<=5;++j)
                        a.draw({x+.264f*j,.74f,z},{.027f,1.04f,.027f},metal);
                }
            }
            continue;
        }
        for(float side:{-1.f,1.f}) {
            const float glassZ=-5+side*4.425f;
            a.draw({x,1.70f,glassZ},{1.45f,1.44f,.075f},glazing);
            a.draw({x+.32f,1.70f,glassZ+side*.06f},{.041f,1.44f,.05f},metal);
        }
    }
    for(float side:{-1.f,1.f}) for(int j=0;j<3;++j) {
        const float x=side*(half+.02f),z=-1.85f-j*3.15f;
        const float y=j==1 ? 2.37f : 1.33f;
        a.draw({x,y,z},{.05f,1.32f,1.30f},glazing);
    }
    return a.finish();
}

Model Model::roofDetails(float width,Building kind) {
    Architecture a;
    const bool cafe=kind==Building::Canteen;
    const float core=kind==Building::Zhiyi ? 5.f : (cafe ? 9.f : 6.8f);
    for(float x:{-width*.26f,width*.26f}) {
        a.draw({x,2.09f,-5.5f},{core+.36f,.14f,5.38f},metal);
        for(int i=0;i<7;++i)
            a.draw({x,.45f+i*.19f,-2.88f},{core-.44f,.105f,.27f},metal);
        for(int i=0;i<3;++i)
            a.draw({x+(i-1)*1.53f,.42f,-1.52f},{1.24f,.84f,1.23f},concrete);
    }
    return a.finish();
}

Model Model::pathLight() {
    Architecture a;
    a.draw({0,.12f,0},{.24f,.24f,.24f},metal);
    a.draw({0,.32f,0},{.20f,.16f,.20f},{{1,.95f,.82f},.47f,0,6},true);
    a.draw({0,.42f,0},{.25f,.04f,.25f},metal);
    return a.finish();
}

// 桥面以中心为原点。相接的独立外梯由 Blender 工程导出。
Model Model::bridge(float width,float length) {
    Architecture a;
    TriMesh white,top;
    box(white,{0,-.33f,0},{width,.54f,length},textured);
    box(top,{0,-.03f,0},{width,.06f,length},textured);
    for(float y:{.18f,.44f,.70f,1.04f})
        a.draw({0,y,-length*.5f},{width-.14f,y>1 ? .075f : .023f,.065f},y>1 ? bronze : metal);
    for(int i=-1;i<=1;++i) a.draw({1.02f*i,.51f,-length*.5f},{.05f,1.04f,.05f},metal);
    for(float sign:{-1.f,1.f}) {
        float x=sign*(width/2-.08f);
        for(float y:{.18f,.44f,.70f,1.04f})
            a.draw({x,y,0},{.065f,y>1 ? .075f : .023f,length},y>1 ? bronze : metal);
        int n=int(std::ceil(length/1.2f));
        for(int i=0;i<=n;++i)
            a.draw({x,.51f,length*(float(i)/n-.5f)},{.045f,1.04f,.045f},metal);
    }
    a.tiled("Wall_WhiteStucco",std::move(white),2.4f);
    a.tiled("Floor_Wood",std::move(top),1.6f);
    return a.finish();
}
