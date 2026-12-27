#pragma once
#include "Camera.h"
#include <array>

struct Scene;
class ResourceManager;

// 漫游控制器只提交姿势，不直接改场景节点。脚踝坐标为人物局部的 (前向距离, 高度)。
struct PlayerPose {
    glm::vec3 origin{0};
    float yaw=0, phase=0, stride=0, crouch=0;
    bool present=false, visible=false, seated=false, airborne=false;
    std::array<glm::vec2,2> ankles{};
    static PlayerPose walking(const Camera& camera,float facing,float phase,float stride);
    static PlayerPose sitting(const glm::mat4& seat);
};

// 每个关节的网格原点就是关节的旋转中心。左右肢体复用同一套网格。
class PlayerRig {
    struct Limb { int arm,forearm,hand,thigh,shin,foot; };
    std::array<Limb,2> limbs{};
    int root=-1,pelvis=-1,torso=-1,head=-1,end=-1;
public:
    void build(Scene& scene,const ResourceManager& assets);
    void pose(Scene& scene,const PlayerPose& state) const;
    bool contains(int i) const { return root>=0 && i>=root && i<end; }
};
