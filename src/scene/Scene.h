#pragma once
#include "Light.h"
#include "assets/ResourceManager.h"
#include "Player.h"

// 网格与高斯的显示模式相互独立。
enum class MeshView { Flat=1, PBR, Parallax, Normal, Roughness, AO, Height, Edge,
                      NoNormal, ConstantRoughness, NoAO };

enum class GIView { Full, NoBounce, Diffuse, Glossy, Environment, Direct, Legacy };
struct GISettings {
    GIView view=GIView::Full;
    float environment=1.f,lampPower=1.f;
    glm::vec3 panelCenter{0},panelU{0},panelV{0},panelRadiance{0}; // center and half edges
    glm::vec3 meshReturn{1},gaussianReturn{1}; // secondary diffuse reflectance multipliers
    glm::vec4 splatMaterial{1,1,1,-1}; // RGB multiplier, optional roughness override
    int bounces=2;
    bool accumulate=true;
    bool screenTrace=true;
    bool dayCycle=false;
};

struct RenderSettings {
    DirectionalLight sun;
    GISettings gi;
    DisplayMode mode=DisplayMode::PBR;
    bool studio=false, shadows=true, gaussianShadow=true;
    MeshView meshView=MeshView::PBR;
    float windTime=0,shadowLift=0;
    int inspected=-1;
    glm::mat4 inspectionTransform{1};
    bool prompt=false;
    bool grassBlades=true;
    PlayerPose player;
};

struct GrassInstance {
    glm::vec4 placement; // X, Z, yaw, uniform scale
    float endDistance;
};

enum class Interaction { None, Inspect, Sit };

struct SceneNode {
    std::string name;
    int parent=-1;
    glm::mat4 local{1},world{1};
    std::vector<int> parts;
    const GaussianModel* gaussian=nullptr; // 由资源管理器持有，实例不复制点云
    Interaction action=Interaction::None;
    glm::vec3 actionCenter{0};
    float reach=0;
    float inspectionRadius=0;
    float worldRadius(float localRadius) const;
};

struct Scene {
    struct Fixture { int node; LampBox shape; };
    std::vector<Fixture> fixtures;
    std::vector<SceneNode> nodes;
    std::vector<int> gaussianNodes;
    int sculpture=-1;
    int tuftPart=-1;
    std::vector<GrassInstance> grass;
    RenderSettings initial;
    Camera camera;
    PlayerRig player;

    // 保留式绘制。位置为父节点局部坐标，旋转按 XYZ 给角度，矩阵为 T · Rz · Ry · Rx · S。
    int draw(const Model& asset,glm::vec3 position,
             glm::vec3 rotation=glm::vec3(0),glm::vec3 scale=glm::vec3(1));
    int draw(const GaussianModel& asset,glm::vec3 position,
             glm::vec3 rotation=glm::vec3(0),glm::vec3 scale=glm::vec3(1));

    int group(const std::string& name,glm::vec3 position,glm::vec3 rotation=glm::vec3(0),
              glm::vec3 scale=glm::vec3(1));
    int attach(int child,int parent,const std::string& name={});
    void updateWorld(int first=0,int end=-1);
    void tag(int node,Interaction action,glm::vec3 center,float reach,float inspectionRadius=0);
    int nearby(glm::vec3 eye) const;
};

Scene buildCampus(const ResourceManager& assets);
void setAreaLight(RenderSettings& settings,const Frame& camera);
