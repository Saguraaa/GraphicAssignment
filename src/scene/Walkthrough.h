#pragma once
#include "Scene.h"
#include <glm/gtc/quaternion.hpp>

// 行走、坐下和检视共享一次 F 交互。场景及世界矩阵在检视期间保持不变。
class Walkthrough {
    Camera camera, saved;
    int active=-1;
    glm::quat rotation{1,0,0,0};
    glm::vec3 center{0};
    float radius=1;
    bool thirdPerson=false;
    float facing=0,phase=0,stride=0;
public:
    explicit Walkthrough(const Scene& scene);
    Interaction action(const Scene& scene) const;
    int candidate(const Scene& scene) const;
    void interact(const Scene& scene);
    void look(const Scene& scene,float dx,float dy);
    void move(float right,float forward,float dt,bool crouch);
    void jump();
    void switchView(const Scene& scene);
    bool isThirdPerson() const { return thirdPerson; }
    Frame frame(const Scene& scene,int width,int height,RenderSettings& settings) const;
};
