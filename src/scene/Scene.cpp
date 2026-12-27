#include "Scene.h"
#include "CampusAssets.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
void addLawn(Scene& scene,const Model& lawn) {
    const auto& blades=lawn.material("Blade");
    std::mt19937 rng(122833);
    auto unit=[&] { return float(rng()>>8)*(1.f/16777216.f); };
    // Blender 导出的每块草坪是一个轴对齐矩形。这里只计算草簇的实例变换。
    for(int i=0;i<int(lawn.parts.size());++i) {
        const auto& part=lawn.parts[i];
        if(&lawn.materials.at(part.material)==&blades) {
            scene.tuftPart=lawn.firstPart+i;
            continue;
        }
        glm::vec2 lo(1e6f),hi(-1e6f);
        for(const auto& v:part.mesh.vertices) {
            glm::vec2 p(v.position.x,v.position.z);
            lo=glm::min(lo,p);
            hi=glm::max(hi,p);
        }
        lo+=.043f;
        hi-=.043f;
        const glm::ivec2 cells=glm::ivec2(glm::ceil((hi-lo)*11.f));
        for(int z=0;z<cells.y;++z) for(int x=0;x<cells.x;++x) {
            const glm::vec2 jitter{unit(),unit()};
            auto p=glm::mix(lo,hi,(glm::vec2(x,z)+jitter)/glm::vec2(cells));
            // 固定每簇的退场距离，避免相机移动时重新随机产生闪烁。
            float rank=unit();
            scene.grass.push_back({{p.x,p.y,unit()*6.283185f,.68f+.62f*unit()},
                                   5.f+10.f*rank*rank*rank});
        }
    }
    scene.draw(lawn,{0,0,0});
}
} // namespace

// 布局只引用已预加载的资产。坐标单位为米，Y 轴向上。
Scene buildCampus(const ResourceManager& assets) {
    using namespace CampusAssets;
    Scene scene;
    scene.initial.sun={-52.f,43.f,4.f};
    scene.draw(assets.model("CampusGround"),{0,0,0});
    addLawn(scene,assets.model("Lawns"));

    const int court=scene.group("SculptureCourt",{0,0,-5.8f});
    const int plinth=scene.attach(scene.draw(assets.model("Plinth"),{0,0,0}),court);
    const int art=scene.draw(assets.gaussian("Statue"),{0,.32f,0});
    scene.sculpture=scene.attach(art,plinth);
    scene.tag(art,Interaction::Inspect,{0,.86f,0},3.95f,2.36f);

    // 记录节点局部碰撞，在场景树装配完毕后统一构造世界空间的行走区域。
    struct Bounds { int node; glm::vec3 offset; glm::vec2 half; float bottom,top; };
    std::vector<Bounds> bounds;
    auto block=[&](int id,glm::vec2 half,float bottom=-1,float top=100,glm::vec3 offset={0,0,0}) {
        bounds.push_back({id,offset,half,bottom,top});
    };
    block(plinth,{2.78f,1.19f},0,.32f);
    block(art,{2.43f,.76f},0,1.78f);
    const auto& pillar=assets.model("Pier");
    int zhiyi=-1;
    for(const auto& b:buildings) {
        const std::string name=b.name;
        const int bays=b.bays,floors=b.floors;
        const auto type=b.kind;
        const int root=scene.group(name,b.position,{0,b.yaw,0});
        if(type==Building::Zhiyi) zhiyi=root;
        const float half=1.5f*bays;
        block(root,{half+.22f,5.42f},-1,100,{0,0,-5});
        block(root,{half+.16f,1.575f},3.52f,4.5f,{0,0,1.575f});
        block(root,{half,1.46f},-.02f,.05f,{0,0,1.46f});
        const int base=scene.attach(scene.group("GroundFloor",{}),root);
        scene.attach(scene.draw(assets.model(name+".Entrance"),{}),base,"Entrance");
        const float signX=type==Building::Canteen ? 0.f : type==Building::Zhiyi ? 7.05f : 5.70f;
        scene.attach(scene.draw(assets.model(name+".Sign"),{signX,4.01f,3.152f}),base,"Sign");
        const int arcade=scene.attach(scene.group("Colonnade",{0,0,2.35f}),base);
        for(int bay=0;bay<=bays;bay+=2) {
            const int id=scene.attach(scene.draw(pillar,{(bay*3-half)*.96f,0,0}),arcade);
            block(id,{.53f,.54f},0,3.93f);
        }
        const auto& typical=assets.model(name+".Standard");
        for(int level=1;level<floors;++level) {
            const auto& model=level==1 && type==Building::Zhiyi ? assets.model(name+".Stone") : typical;
            scene.attach(scene.draw(model,{0,4.5f+3.6f*(level-1),0}),root,"Level"+std::to_string(level+1));
        }
        if(type!=Building::Zhiyi)
            scene.attach(scene.draw(assets.model(name+".Roof"),{0,4.5f+3.6f*(floors-1),0}),root,"Roof");
    }
    for(int side:{-1,1}) {
        const int tower=scene.attach(scene.group(side<0 ? "TowerA" : "TowerB",{10.35f*side,11.7f,0}),zhiyi);
        for(int i=0;i<7;++i) {
            const int phase=i==0 || i==4 ? 1 : (i==1 || i==5 ? 2 : 0);
            const int opening=2+(i<3 ? side : -side);
            const auto& part=assets.model(towerName(opening,phase));
            scene.attach(scene.draw(part,{0,i*3.6f,0}),tower,"Level"+std::to_string(i+4));
        }
        scene.attach(scene.draw(assets.model("Zhiyi.Roof"),{0,25.2f,0}),tower,"Roof");
    }

    // 致艺楼前沿 Z 轴的步行天桥。局部坐标随致艺楼一起变换。
    const int bridge=scene.attach(scene.group("Skybridge",{-8.45f,4.5f,5.05f},{0,90,0}),zhiyi);
    constexpr float width=bridgeWidth,length=bridgeLength,run=stairRun;
    scene.attach(scene.draw(assets.model("WoodDeck"),{}),bridge);
    block(bridge,{width/2,length/2},-.6f,0);
    block(bridge,{width/2,.14f},0,1.5f,{0,0,-length/2});
    for(float side:{-1.f,1.f}) {
        block(bridge,{.23f,length/2},-.6f,1.14f,{side*(width/2-.08f),0,0});
        for(float z:{-8.f,-1.f,6.f}) {
            int id=scene.attach(scene.draw(pillar,{side*1.52f,-4.5f,z}),bridge);
            block(id,{.50f,.52f},0,3.93f);
        }
    }
    int stairs=scene.attach(scene.draw(assets.model("OutdoorStairs"),{0,0,length/2}),bridge);
    for(int i=0;i<stairCount;++i) {
        const float y=-stairRise*i/stairCount,z=(i+.5f)*run/stairCount;
        for(float side:{-1.f,1.f})
            block(stairs,{.24f,.5f*run/stairCount+.001f},y-.51f,y+1.1f,{side*(width/2-.08f),0,z});
    }

    // 展位局部 +Z 为模型正面。转向中央步道，支架底座稍偏后，给前伸的翼件留空间。
    const int pad=scene.draw(assets.model("ExhibitionPlaza"),{0,0,21.6f});
    const int slot=scene.draw(assets.gaussian("Mecha"),{0,0,0},{0,180,0});
    scene.attach(slot,pad,"LargeModelAnchor");
    scene.tag(slot,Interaction::Inspect,{0,5.92f,0},10.5f,8.65f);
    block(slot,{2.38f,3.4f},0,12,{.09f,0,-1.76f});

    const auto& bench=assets.model("Bench");
    const int seating=scene.group("Seating",{0,0,0});
    auto seat=[&](const char* name,float x,float z,float yaw) {
        int id=scene.attach(scene.draw(bench,{x,0,z},{0,yaw,0}),seating,name);
        scene.tag(id,Interaction::Sit,{0,.65f,0},2.6f);
        block(id,{1.36f,.5f},0,.448f);
    };
    seat("LawnBench",-5.9f,-10.25f,30);
    seat("EastBench",6.2f,10.28f,180);
    seat("WestBench",-6.2f,10.28f,180);

    const auto& lamp=assets.model("PathLight");
    for(float side:{-1.f,1.f}) {
        for(float x:{3.8f,7.6f,11.3f}) {
            int id=scene.attach(scene.draw(lamp,{side*x,0,-9.26f}),-1,"LawnLight");
            block(id,{.26f,.26f},0,.44f);
        }
        for(float z:{15.2f,21.6f,28.f}) {
            int id=scene.attach(scene.draw(lamp,{side*7.89f,0,z}),-1,"PadLight");
            block(id,{.26f,.26f},0,.44f);
        }
    }
    const int planting=scene.group("Planting",{});
    const int avenue=scene.attach(scene.group("Avenue",{}),planting);
    const int grove=scene.attach(scene.group("Grove",{}),planting);
    const int borders=scene.attach(scene.group("Shrubs",{}),planting);
    const auto& planter=assets.model("Planter");
    int sequence=0;
    for(const auto& tree:trees()) {
        const bool near=tree.name=="Jacaranda.Walk";
        // 以独立树池挂接树木，碰撞宽度不随树冠缩放和朝向变化。
        const int site=scene.attach(scene.group("TreeSite",{tree.x,0,tree.z}),near ? avenue : grove);
        if(near) scene.attach(scene.draw(planter,{}),site);
        float s=tree.size*.308f;
        const float yaw=float((sequence++*137)%360);
        scene.attach(scene.draw(assets.model(tree.name),{0,near ? .124f : -.026f,0},
                                {0,yaw,0},{s*.76f,s,s*.79f}),site);
        block(site,{.92f,.92f},0,3.2f);
    }
    // 低矮灌木成组栽在草地边缘，给雕塑、长椅和步道留出视线与通行空间。
    const auto& shrubs=assets.model("Shrub.Border");
    const auto& groundCover=assets.model("Shrub.Ground");
    const auto& ferns=assets.model("Fern");
    const auto& flowers=assets.model("Periwinkle");
    auto border=[&](float x,float z,float yaw,float scale) {
        scene.attach(scene.draw(shrubs,{x,-.008f,z},{0,yaw,0},glm::vec3(scale)),borders);
    };
    for(float sign:{-1.f,1.f}) {
        border(sign*7.4f,-8.48f,sign*7.f,.56f);
        border(sign*9.9f,-5.6f,sign*88.f,.68f);
        border(sign*10.4f,5.2f,sign*83.f,.72f);
        border(sign*6.82f,8.65f,sign*176.f,.57f);
        border(sign*4.25f,-3.86f,sign*13.f,.33f);
        // 林下蕨类和长春花沿草坪边缘布置，不占用步道或展品的检视空间。
        for(const auto& p:{glm::vec3(8.4f,0,-7.15f),glm::vec3(4.0f,0,-5.1f),
                           glm::vec3(9.35f,0,5.65f),glm::vec3(5.74f,0,7.65f)}) {
            float angle=sign*(15.f+p.x*3.7f);
            scene.attach(scene.draw(ferns,{sign*p.x,.0f,p.z},{0,angle,0},glm::vec3(.91f)),borders);
        }
        for(const auto& p:{glm::vec3(3.90f,0,-3.58f),glm::vec3(3.42f,0,-5.3f),
                           glm::vec3(6.08f,0,7.28f),glm::vec3(4.15f,0,7.77f)}) {
            float angle=sign*(p.z<-4.f ? 76.f : -12.f);
            scene.attach(scene.draw(flowers,{sign*p.x,0,p.z},{0,angle,0},glm::vec3(1.50f)),borders);
        }
        for(int i=0;i<5;++i) {
            float x=sign*(3.43f+.79f*i);
            float z=8.f-.17f*(i%2);
            scene.attach(scene.draw(groundCover,{x,0,z},{0,sign*(31.f+68.f*i),0},glm::vec3(1.62f)),borders);
        }
    }
    scene.player.build(scene,assets);
    scene.updateWorld();
    const glm::vec3 focus(scene.nodes[art].world*glm::vec4(0,.86f,0,1));
    scene.camera=Camera(focus,{0,1.64f,1.5f},{-22.7f,-16.6f},{20.6f,32.6f});
    scene.camera.stairFlight(scene.nodes[stairs].world,width,run,stairRise,stairCount);
    for(auto& b:bounds) {
        auto transform=glm::translate(scene.nodes[b.node].world,b.offset);
        float y=transform[3].y;
        scene.camera.block(transform,b.half,y+b.bottom,y+b.top);
    }
    scene.player.pose(scene,PlayerPose::walking(scene.camera,0,0,0));
    return scene;
}

// Portable softbox, at upper left of the camera and facing the subject.
void setAreaLight(RenderSettings& settings,const Frame& camera) {
    auto m=glm::inverse(camera.view);
    settings.gi.panelCenter=glm::vec3(m*glm::vec4(-1.2f,1.25f,-.65f,1.f));
    settings.gi.panelU=glm::vec3(m[0])*1.1f;
    settings.gi.panelV=glm::vec3(m[1])*.82f;
    settings.gi.panelRadiance={15.f,9.5f,6.f};
}

float SceneNode::worldRadius(float localRadius) const {
    // AᵀA 最大特征值不超过最大绝对行和。无剪切时恰为最大轴缩放的平方。
    const glm::mat3 linear(world);
    const auto gram=glm::transpose(linear)*linear;
    float bound=0;
    for(int i=0;i<3;++i)
        bound=std::max(bound,glm::dot(glm::abs(gram[i]),glm::vec3(1)));
    return localRadius*std::sqrt(bound);
}

int Scene::group(const std::string& name,glm::vec3 position,glm::vec3 rotation,glm::vec3 scale) {
    for(int i=0;i<3;++i)
        if(!std::isfinite(position[i]) || !std::isfinite(rotation[i]) ||
           !std::isfinite(scale[i]) || scale[i]==0)
            throw std::runtime_error("Invalid transform for "+name);
    auto local=glm::translate(glm::mat4(1),position);
    const auto r=glm::radians(rotation);
    local=glm::rotate(local,r.z,glm::vec3(0,0,1));
    local=glm::rotate(local,r.y,glm::vec3(0,1,0));
    local=glm::rotate(local,r.x,glm::vec3(1,0,0));
    nodes.push_back({name,-1,glm::scale(local,scale),glm::mat4(1),{}});
    return int(nodes.size())-1;
}

int Scene::attach(int child,int parent,const std::string& name) {
    if(child<0 || child>=int(nodes.size()) || parent < -1 || parent>=child)
        throw std::runtime_error("A parent must precede its child");
    nodes[child].parent=parent;
    if(!name.empty()) nodes[child].name=name;
    return child;
}

int Scene::draw(const Model& model,glm::vec3 position,glm::vec3 rotation,glm::vec3 scale) {
    const int root=group(model.name,position,rotation,scale);
    for(const auto& lamp:model.lamps) fixtures.push_back({root,lamp});
    // 没有节点层级的模型将全部材质部件挂在实例根上。
    if(model.nodes.empty())
        for(int i=0;i<int(model.parts.size());++i) nodes[root].parts.push_back(model.firstPart+i);
    const int first=int(nodes.size());
    for(const auto& node:model.nodes) {
        const int p=node.parent<0 ? root : first+node.parent;
        nodes.push_back({node.name,p,node.local,glm::mat4(1),{}});
        for(int part:node.parts) nodes.back().parts.push_back(model.firstPart+part);
    }
    return root;
}

int Scene::draw(const GaussianModel& asset,glm::vec3 position,glm::vec3 rotation,glm::vec3 scale) {
    const int id=group(asset.name,position,rotation,scale);
    nodes[id].gaussian=&asset;
    gaussianNodes.push_back(id);
    return id;
}

void Scene::updateWorld(int first,int end) {
    // 父节点始终排在子节点之前。颜色和阴影共用计算结果。
    if(end<0) end=int(nodes.size());
    for(int i=first;i<end;++i) {
        auto& node=nodes.at(i);
        node.world=node.parent<0 ? node.local : nodes.at(node.parent).world*node.local;
        const auto det=glm::determinant(glm::mat3(node.world));
        if(!std::isfinite(det) || std::abs(det)<1e-15f)
            throw std::runtime_error("Singular transform for "+node.name);
    }
}

void Scene::tag(int node,Interaction action,glm::vec3 center,float reach,float inspectionRadius) {
    auto& item=nodes.at(node);
    item.action=action;
    item.actionCenter=center;
    item.reach=reach;
    item.inspectionRadius=inspectionRadius;
}

int Scene::nearby(glm::vec3 eye) const {
    int selected=-1;
    float best=1e6f;
    for(int i=0;i<int(nodes.size());++i) {
        const auto& item=nodes[i];
        if(item.action==Interaction::None) continue;
        const auto p=glm::vec3(item.world*glm::vec4(item.actionCenter,1));
        const float d=glm::distance(p,eye);
        if(d<best && d<=item.reach) { selected=i; best=d; }
    }
    return selected;
}
