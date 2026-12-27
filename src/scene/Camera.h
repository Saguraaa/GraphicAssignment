#pragma once
#include "render/Angel.h"

struct Frame {
    glm::mat4 view, projection;
    glm::vec3 eye;
    int width, height;
};

// Orbit and first-person share a viewing direction. The orbit pivot is
// independent of the saved walking position.
class Camera {
    struct Blocker {
        glm::mat4 localFromWorld;
        glm::vec2 halfSize;
        float bottom,top;
    };
    std::vector<Blocker> blockers;
    // 与台阶碰撞盒共用局部坐标。镜头在踏面中心之间沿连续坡线移动。
    struct StairFlight {
        glm::mat4 localFromWorld;
        float halfWidth, top, run, rise, tread;
    };
    std::vector<StairFlight> stairs;
    glm::vec2 minXZ{0}, maxXZ{0};
    glm::vec3 target{0}, walker{0};
    float yaw = -.34f, pitch = .20f, distance = 6.3f;
    float walkYaw = 0, walkPitch = .08f;
    glm::vec3 back() const;
    bool walking = false;
    float feet=0,verticalSpeed=0,eyeHeight=1.64f,eyeOffset=0;
    bool grounded=true;
    bool fits(glm::vec2 p,float height,float& floor,float& ceiling) const;
    float stairOffset(glm::vec2 p) const;
    glm::vec3 clearTreads(glm::vec3 pivot,glm::vec3 arm) const;
    float followDistance(glm::vec3 pivot,glm::vec3 direction) const;
public:
    Camera()=default;
    Camera(glm::vec3 focus,glm::vec3 start,glm::vec2 minimum,glm::vec2 maximum)
        : minXZ(minimum), maxXZ(maximum), target(focus), walker(start) {}
    void block(const glm::mat4& world,glm::vec2 halfSize,float bottom=-1,float top=100) {
        blockers.push_back({glm::inverse(world),halfSize,bottom,top});
    }
    void stairFlight(const glm::mat4& world,float width,float run,float rise,int count);
    bool isWalking() const { return walking; }
    void setOrbit(glm::vec3 eye,glm::vec3 focus);
    void setOrbit(float azimuth,float elevation,float radius) {
        yaw=glm::radians(azimuth);
        pitch=glm::radians(elevation);
        distance=radius;
    }
    void toggle();
    void drag(float dx, float dy, bool pan);
    void zoom(float amount);
    void move(float right, float forward, float dt, bool crouch);
    void jump();
    bool onGround() const { return grounded; }
    glm::vec3 position() const { return walker; }
    glm::vec3 bodyPosition() const { return {walker.x,walker.y-eyeHeight,walker.z}; }
    float footHeight(glm::vec2 p) const;
    float heading() const { return walkYaw; }
    float crouchAmount() const { return (1.64f-eyeHeight)/.62f; }
    void sit(const glm::mat4& seat);
    Frame makeFrame(int width, int height,bool thirdPerson=false) const;
};
